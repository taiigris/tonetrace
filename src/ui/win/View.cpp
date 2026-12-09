#include "ui/win/View.h"

#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>

#include "core/Platform.h"

namespace ttr::win {

double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ============================================================ View

void View::addChild(std::unique_ptr<View> child) {
    child->parent_ = this;
    children_.push_back(std::move(child));
    setNeedsDisplay();
}

void View::removeChild(View* child) {
    if (Host* h = host()) {
        std::function<void(View*)> forgetAll = [&](View* v) {
            h->forget(v);
            for (const auto& c : v->children_) forgetAll(c.get());
        };
        forgetAll(child);
    }
    children_.erase(std::remove_if(children_.begin(), children_.end(), [&](const std::unique_ptr<View>& c) { return c.get() == child; }), children_.end());
    setNeedsDisplay();
}

Host* View::host() const {
    const View* v = this;
    while (v->parent_) v = v->parent_;
    return v->host_;
}

void View::setFrame(const Rect& r) {
    if (r == frame_) return;
    frame_ = r;
    layout();
    setNeedsDisplay();
}

void View::setHidden(bool hidden) {
    if (hidden == hidden_) return;
    hidden_ = hidden;
    setNeedsDisplay();
}

Point View::toWindow(Point p) const {
    for (const View* v = this; v; v = v->parent_) {
        p.x += v->frame_.x;
        p.y += v->frame_.y;
    }
    return p;
}

Point View::fromWindow(Point p) const {
    const Point o = toWindow({0, 0});
    return {p.x - o.x, p.y - o.y};
}

void View::setNeedsDisplay() {
    if (Host* h = host()) h->setNeedsDisplay();
}

void View::drawTree(Gfx& g) {
    if (hidden_ || opacity <= 0.0) return;
    const Point saved = g.origin();
    g.translate(frame_.x, frame_.y);
    if (opacity < 1.0) g.pushOpacity(opacity);
    draw(g);
    if (clipsChildren) g.pushClip(bounds());
    for (const auto& c : children_) c->drawTree(g);
    if (clipsChildren) g.popClip();
    if (opacity < 1.0) g.popOpacity();
    g.setOrigin(saved);
}

View* View::hitTest(Point p) {
    if (hidden_ || !frame_.contains(p)) return nullptr;
    const Point local{p.x - frame_.x, p.y - frame_.y};
    for (auto it = children_.rbegin(); it != children_.rend(); ++it)
        if (View* hit = (*it)->hitTest(local)) return hit;
    return acceptsMouse() ? this : nullptr;
}

// ============================================================ Host internals

namespace {

std::wstring wide(const std::string& s) { return ttr::widen(s); }

HMODULE thisModule() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&thisModule), &m);
    return m;
}

// One window class per loaded copy of the module (a host may load two Tonetrace builds side by side).
std::mutex classMutex;
int classUsers = 0;
std::wstring className() {
    wchar_t name[64];
    swprintf(name, 64, L"TonetraceEditor_%p", static_cast<void*>(thisModule()));
    return name;
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* host = reinterpret_cast<Host*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (host && host->hwnd() == hwnd) return LRESULT(host->handleMessage(msg, wParam, lParam));
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool registerClass() {
    std::lock_guard<std::mutex> guard(classMutex);
    if (classUsers++ > 0) return true;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = thisModule();
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    const std::wstring name = className();
    wc.lpszClassName = name.c_str();
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        --classUsers;
        return false;
    }
    return true;
}

void unregisterClass() {
    std::lock_guard<std::mutex> guard(classMutex);
    if (--classUsers == 0) UnregisterClassW(className().c_str(), thisModule());
}

unsigned currentModifiers() {
    unsigned m = 0;
    if (GetKeyState(VK_SHIFT) & 0x8000) m |= kShift;
    if (GetKeyState(VK_CONTROL) & 0x8000) m |= kControl;
    if (GetKeyState(VK_MENU) & 0x8000) m |= kAlt;
    return m;
}

// ---- drag out: a CF_HDROP data object and a drop source ----

class FileDataObject final : public IDataObject {
public:
    explicit FileDataObject(const std::wstring& path) : path_(path) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (riid == IID_IUnknown || riid == IID_IDataObject) { *out = static_cast<IDataObject*>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = --refs_;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* f, STGMEDIUM* m) override {
        if (QueryGetData(f) != S_OK) return DV_E_FORMATETC;
        const size_t bytes = sizeof(DROPFILES) + (path_.size() + 2) * sizeof(wchar_t);
        HGLOBAL mem = GlobalAlloc(GHND, bytes);
        if (!mem) return E_OUTOFMEMORY;
        auto* drop = static_cast<DROPFILES*>(GlobalLock(mem));
        drop->pFiles = sizeof(DROPFILES);
        drop->fWide = TRUE;
        std::memcpy(reinterpret_cast<char*>(drop) + sizeof(DROPFILES), path_.c_str(), path_.size() * sizeof(wchar_t));
        GlobalUnlock(mem);
        m->tymed = TYMED_HGLOBAL;
        m->hGlobal = mem;
        m->pUnkForRelease = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* f) override {
        return f && f->cfFormat == CF_HDROP && (f->tymed & TYMED_HGLOBAL) && f->dwAspect == DVASPECT_CONTENT ? S_OK : DV_E_FORMATETC;
    }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) override { out->ptd = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction, IEnumFORMATETC** out) override {
        if (direction != DATADIR_GET) return E_NOTIMPL;
        FORMATETC f{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        return SHCreateStdEnumFmtEtc(1, &f, out);
    }
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }

private:
    std::atomic<ULONG> refs_{1};
    std::wstring path_;
};

class DropSource final : public IDropSource {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (riid == IID_IUnknown || riid == IID_IDropSource) { *out = static_cast<IDropSource*>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = --refs_;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape, DWORD keys) override {
        if (escape) return DRAGDROP_S_CANCEL;
        if (!(keys & MK_LBUTTON)) return DRAGDROP_S_DROP;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }

private:
    std::atomic<ULONG> refs_{1};
};

// ---- drop in: files dragged onto the editor ----

std::string firstDroppedFile(IDataObject* data) {
    FORMATETC f{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM m{};
    if (!data || FAILED(data->GetData(&f, &m))) return {};
    std::string path;
    if (auto drop = static_cast<HDROP>(GlobalLock(m.hGlobal))) {
        wchar_t file[MAX_PATH * 4];
        if (DragQueryFileW(drop, 0, file, UINT(std::size(file)))) path = ttr::narrow(file);
        GlobalUnlock(m.hGlobal);
    }
    ReleaseStgMedium(&m);
    return path;
}

class DropTarget final : public IDropTarget {
public:
    explicit DropTarget(Host* host) : host_(host) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (riid == IID_IUnknown || riid == IID_IDropTarget) { *out = static_cast<IDropTarget*>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = --refs_;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
        path_ = firstDroppedFile(data);
        acceptable_ = !path_.empty() && host_->onDropFile && (!host_->acceptsDropFile || host_->acceptsDropFile(path_));
        if (host_->onDragHover) host_->onDragHover(true, acceptable_);
        *effect = acceptable_ ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override {
        *effect = acceptable_ ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override {
        if (host_->onDragHover) host_->onDragHover(false, false);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
        if (host_->onDragHover) host_->onDragHover(false, false);
        const std::string path = firstDroppedFile(data);
        const bool ok = !path.empty() && host_->onDropFile && host_->onDropFile(path);
        *effect = ok ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }

private:
    std::atomic<ULONG> refs_{1};
    Host* host_;
    std::string path_;
    bool acceptable_ = false;
};

}  // namespace

struct Host::Impl {
    ID2D1HwndRenderTarget* target = nullptr;
    DropTarget* dropTarget = nullptr;
    bool oleInitialized = false;
    bool dropRegistered = false;
    bool needsPaint = false;
};

// ============================================================ Host

Host::Host(std::unique_ptr<View> root) : root_(std::move(root)), impl_(std::make_unique<Impl>()) {
    root_->host_ = this;
}

Host::~Host() {
    detachFromWindow();
    root_->host_ = nullptr;
}

void Host::resize(double width, double height) { root_->setFrame({0, 0, width, height}); }

bool Host::attachToWindow(HWND parent, int pixelW, int pixelH) {
    detachFromWindow();
    if (!registerClass()) return false;
    const HRESULT ole = OleInitialize(nullptr);
    impl_->oleInitialized = SUCCEEDED(ole);
    hwnd_ = CreateWindowExW(0, className().c_str(), L"Tonetrace", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, pixelW, pixelH, parent,
                            nullptr, thisModule(), this);
    if (!hwnd_) {
        unregisterClass();
        if (impl_->oleInitialized) OleUninitialize();
        impl_->oleInitialized = false;
        return false;
    }
    const UINT dpi = GetDpiForWindow(hwnd_);
    scale_ = dpi > 0 ? dpi / 96.0 : 1.0;
    impl_->dropTarget = new DropTarget(this);
    impl_->dropRegistered = impl_->oleInitialized && SUCCEEDED(RegisterDragDrop(hwnd_, impl_->dropTarget));
    if (!impl_->dropRegistered) DragAcceptFiles(hwnd_, TRUE);  // a host thread without OLE: plain WM_DROPFILES
    resize(pixelW / scale_, pixelH / scale_);
    return true;
}

void Host::detachFromWindow() {
    if (!hwnd_) return;
    setTimer(0, nullptr);
    if (impl_->dropRegistered) RevokeDragDrop(hwnd_);
    impl_->dropRegistered = false;
    if (impl_->dropTarget) impl_->dropTarget->Release();
    impl_->dropTarget = nullptr;
    releaseTarget();
    HWND h = hwnd_;
    hwnd_ = nullptr;
    SetWindowLongPtrW(h, GWLP_USERDATA, 0);
    DestroyWindow(h);
    unregisterClass();
    if (impl_->oleInitialized) OleUninitialize();
    impl_->oleInitialized = false;
    capture_ = hover_ = nullptr;
}

void Host::setPixelSize(int w, int h) {
    if (!hwnd_) return;
    SetWindowPos(hwnd_, nullptr, 0, 0, w, h, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
}

void Host::createTarget() {
    if (impl_->target || !hwnd_) return;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties();
    props.dpiX = props.dpiY = float(96.0 * scale_);
    d2dFactory()->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(UINT32(rc.right), UINT32(rc.bottom))), &impl_->target);
    if (impl_->target) impl_->target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}

void Host::releaseTarget() {
    if (impl_->target) impl_->target->Release();
    impl_->target = nullptr;
}

void Host::setNeedsDisplay() {
    if (hwnd_ && !impl_->needsPaint) {
        impl_->needsPaint = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void Host::paint() {
    impl_->needsPaint = false;
    if (!hwnd_) return;
    createTarget();
    if (!impl_->target) return;
    const double t0 = nowSeconds();
    impl_->target->BeginDraw();
    {
        Gfx g(impl_->target);
        root_->drawTree(g);
        g.setOrigin({0, 0});
        drawOverlay(g);
    }
    const HRESULT hr = impl_->target->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) releaseTarget();
    ++drawCount_;
    lastFrameMs_ = (nowSeconds() - t0) * 1000.0;
}

bool Host::writePng(const std::string& path, double scale) {
    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    const UINT w = UINT(std::lround(width() * scale)), h = UINT(std::lround(height() * scale));
    IWICBitmap* bitmap = nullptr;
    ID2D1RenderTarget* rt = nullptr;
    bool ok = SUCCEEDED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap));
    if (ok) {
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                                           D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                                                           float(96.0 * scale), float(96.0 * scale));
        ok = SUCCEEDED(d2dFactory()->CreateWicBitmapRenderTarget(bitmap, props, &rt));
    }
    if (ok) {
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        rt->BeginDraw();
        {
            Gfx g(rt);
            root_->drawTree(g);
            g.setOrigin({0, 0});
            drawOverlay(g);
        }
        ok = SUCCEEDED(rt->EndDraw());
        ++drawCount_;
    }
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    if (ok) ok = SUCCEEDED(wic->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(wide(path).c_str(), GENERIC_WRITE));
    if (ok) ok = SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) && SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache));
    if (ok) ok = SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr));
    if (ok) {
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppPBGRA;
        ok = SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&format)) && SUCCEEDED(frame->WriteSource(bitmap, nullptr)) &&
             SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    }
    for (IUnknown* u : std::initializer_list<IUnknown*>{frame, encoder, stream, rt, bitmap, wic})
        if (u) u->Release();
    return ok;
}

// ---- input ----

void Host::forget(View* v) {
    if (capture_ == v) capture_ = nullptr;
    if (hover_ == v) hover_ = nullptr;
    if (keyView_ == v) keyView_ = nullptr;
}

void Host::sendMouseDown(Point p, unsigned modifiers, int clicks, bool right) {
    toolTipShown_ = false;
    pointerRestSince_ = nowSeconds();
    View* v = root_->hitTest(p);
    capture_ = right ? nullptr : v;
    if (!v) return;
    v->mouseDown({v->fromWindow(p), modifiers, clicks, right});
}

void Host::sendMouseDragged(Point p, unsigned modifiers) {
    lastPointer_ = p;
    if (capture_) capture_->mouseDragged({capture_->fromWindow(p), modifiers, 1, false});
}

void Host::sendMouseUp(Point p, unsigned modifiers) {
    View* v = capture_;
    capture_ = nullptr;
    if (v) v->mouseUp({v->fromWindow(p), modifiers, 1, false});
    dispatchHover(p, modifiers);
}

void Host::dispatchHover(Point p, unsigned modifiers) {
    View* v = root_->hitTest(p);
    if (v != hover_) {
        if (hover_) hover_->mouseExited();
        hover_ = v;
        if (hover_) hover_->mouseEntered();
        toolTipShown_ = false;
        setNeedsDisplay();
    }
    if (hover_ && hover_->wantsMouseMoved()) hover_->mouseMoved({hover_->fromWindow(p), modifiers, 0, false});
}

void Host::sendMouseMoved(Point p, unsigned modifiers) {
    if (p.x != lastPointer_.x || p.y != lastPointer_.y) {
        pointerRestSince_ = nowSeconds();
        if (toolTipShown_) { toolTipShown_ = false; setNeedsDisplay(); }
    }
    lastPointer_ = p;
    if (capture_) { sendMouseDragged(p, modifiers); return; }
    dispatchHover(p, modifiers);
}

void Host::sendMouseLeft() {
    if (hover_) hover_->mouseExited();
    hover_ = nullptr;
    if (toolTipShown_) { toolTipShown_ = false; setNeedsDisplay(); }
    lastPointer_ = {-1, -1};
}

void Host::sendWheel(Point p, double dx, double dy, unsigned modifiers, bool precise) {
    for (View* v = root_->hitTest(p); v; v = v->parent())
        if (v->wheel({v->fromWindow(p), modifiers, dx, dy, precise})) return;
}

bool Host::sendKey(const KeyEvent& e) {
    if (keyView_ && !keyView_->hidden()) return keyView_->keyDown(e);
    return root_->keyDown(e);
}

void Host::click(View* v, Point inView) {
    const Point p = v->toWindow(inView);
    sendMouseDown(p);
    sendMouseUp(p);
}

void Host::clickCentre(View* v) { click(v, {v->frame().w / 2, v->frame().h / 2}); }

// ---- timer and tooltips ----

void Host::setTimer(double hz, std::function<void()> tick) {
    tick_ = std::move(tick);
    if (!hwnd_) { timerHz_ = 0; return; }
    if (hz <= 0) {
        KillTimer(hwnd_, 1);
        timerHz_ = 0;
        return;
    }
    if (hz == timerHz_) return;
    timerHz_ = hz;
    SetTimer(hwnd_, 1, UINT(std::max(10.0, 1000.0 / hz)), nullptr);
}

void Host::updateToolTip() {
    const bool rested = hover_ && !hover_->toolTip.empty() && !capture_ && lastPointer_.x >= 0 && nowSeconds() - pointerRestSince_ > 0.7;
    if (rested && !toolTipShown_) {
        toolTipShown_ = true;
        toolTipText_ = hover_->toolTip;
        toolTipAt_ = lastPointer_;
        setNeedsDisplay();
    }
}

void Host::drawOverlay(Gfx& g) {
    if (!toolTipShown_ || toolTipText_.empty()) return;
    const Font f = uiFont(12);
    const double maxW = 360;
    const double textW = std::min(maxW, g.textWidth(toolTipText_, f));
    const double textH = g.wrappedHeight(toolTipText_, textW + 1, f);
    Rect box{toolTipAt_.x + 12, toolTipAt_.y + 20, textW + 18, textH + 12};
    if (box.maxX() > width() - 4) box.x = std::max(4.0, width() - 4 - box.w);
    if (box.maxY() > height() - 4) box.y = std::max(4.0, toolTipAt_.y - 8 - box.h);
    g.fillRounded(box, 5, hex(0x24272C, 0.98));
    g.strokeRounded(box, 5, hex(0x3A3F48));
    g.textWrapped(toolTipText_, box.inset(9, 6), f, hex(0xE7E9EC));
}

// ---- platform services ----

void Host::showMenu(const std::vector<std::string>& items, const std::vector<int>& checked, const std::vector<bool>& enabled, View* anchor,
                    std::function<void(int)> chosen) {
    if (!hwnd_) return;
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i] == "-") { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); continue; }
        UINT flags = MF_STRING;
        if (i < checked.size() && checked[i]) flags |= MF_CHECKED;
        if (i < enabled.size() && !enabled[i]) flags |= MF_GRAYED;
        AppendMenuW(menu, flags, UINT_PTR(i + 1), wide(items[i]).c_str());
    }
    const Point at = anchor ? anchor->toWindow({0, anchor->frame().h + 4}) : lastPointer_;
    POINT screen{LONG(std::lround(at.x * scale_)), LONG(std::lround(at.y * scale_))};
    ClientToScreen(hwnd_, &screen);
    const int picked = int(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, screen.x, screen.y, hwnd_, nullptr));
    DestroyMenu(menu);
    capture_ = nullptr;
    if (picked > 0 && chosen) chosen(picked - 1);
}

namespace {
std::string runFileDialog(HWND owner, bool save, const std::string& title, const std::vector<std::string>& extensions, const std::string& defaultName) {
    IFileDialog* dialog = nullptr;
    const HRESULT made = save ? CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(reinterpret_cast<IFileSaveDialog**>(&dialog)))
                              : CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(reinterpret_cast<IFileOpenDialog**>(&dialog)));
    if (FAILED(made) || !dialog) return {};
    std::wstring pattern;
    for (const std::string& ext : extensions) pattern += (pattern.empty() ? L"*." : L";*.") + wide(ext);
    const std::wstring label = save ? L"MIDI file" : L"Audio files";
    COMDLG_FILTERSPEC spec{label.c_str(), pattern.c_str()};
    if (!pattern.empty()) dialog->SetFileTypes(1, &spec);
    dialog->SetTitle(wide(title).c_str());
    if (save) {
        if (!extensions.empty()) dialog->SetDefaultExtension(wide(extensions.front()).c_str());
        dialog->SetFileName(wide(defaultName).c_str());
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST));
    std::string result;
    if (SUCCEEDED(dialog->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item)) && item) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) result = ttr::narrow(path);
            CoTaskMemFree(path);
            item->Release();
        }
    }
    dialog->Release();
    return result;
}
}  // namespace

std::string Host::openFileDialog(const std::string& title, const std::vector<std::string>& extensions) {
    if (!hwnd_) return {};
    capture_ = nullptr;
    return runFileDialog(hwnd_, false, title, extensions, {});
}

std::string Host::saveFileDialog(const std::string& title, const std::string& defaultName, const std::string& extension) {
    if (!hwnd_) return {};
    capture_ = nullptr;
    return runFileDialog(hwnd_, true, title, {extension}, defaultName);
}

bool Host::copyText(const std::string& text) {
    if (!OpenClipboard(hwnd_)) return false;
    EmptyClipboard();
    const std::wstring w = wide(text);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    bool ok = false;
    if (mem) {
        std::memcpy(GlobalLock(mem), w.c_str(), (w.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(mem);
        ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        if (!ok) GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

bool Host::openFolder(const std::string& path) {
    return reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", wide(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

bool Host::dragFile(const std::string& path) {
    if (!hwnd_ || !impl_->oleInitialized || inDrag_) return false;
    inDrag_ = true;
    capture_ = nullptr;
    ReleaseCapture();
    auto* data = new FileDataObject(wide(path));
    auto* source = new DropSource();
    DWORD effect = 0;
    const HRESULT hr = DoDragDrop(data, source, DROPEFFECT_COPY, &effect);
    data->Release();
    source->Release();
    inDrag_ = false;
    return hr == DRAGDROP_S_DROP;
}

// ---- window procedure ----

long long Host::handleMessage(unsigned msg, unsigned long long wParam, long long lParam) {
    HWND h = hwnd_;
    auto pointAt = [&](LPARAM lp) { return Point{GET_X_LPARAM(lp) / scale_, GET_Y_LPARAM(lp) / scale_}; };
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            paint();
            EndPaint(h, &ps);
            return 0;
        }
        case WM_SIZE: {
            const int w = LOWORD(lParam), hgt = HIWORD(lParam);
            if (impl_->target) impl_->target->Resize(D2D1::SizeU(UINT32(w), UINT32(hgt)));
            resize(w / scale_, hgt / scale_);
            return 0;
        }
        case WM_DPICHANGED_AFTERPARENT: {
            const UINT dpi = GetDpiForWindow(h);
            scale_ = dpi > 0 ? dpi / 96.0 : 1.0;
            releaseTarget();
            RECT rc;
            GetClientRect(h, &rc);
            resize(rc.right / scale_, rc.bottom / scale_);
            setNeedsDisplay();
            return 0;
        }
        case WM_TIMER:
            if (tick_) tick_();
            updateToolTip();
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            SetFocus(h);
            SetCapture(h);
            sendMouseDown(pointAt(lParam), currentModifiers(), msg == WM_LBUTTONDBLCLK ? 2 : 1);
            return 0;
        case WM_RBUTTONDOWN:
            SetFocus(h);
            sendMouseDown(pointAt(lParam), currentModifiers(), 1, true);
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            sendMouseMoved(pointAt(lParam), currentModifiers());
            return 0;
        }
        case WM_LBUTTONUP:
            if (GetCapture() == h) ReleaseCapture();
            sendMouseUp(pointAt(lParam), currentModifiers());
            return 0;
        case WM_CAPTURECHANGED:
            if (capture_ && !inDrag_) {
                View* v = capture_;
                capture_ = nullptr;
                v->mouseUp({v->fromWindow(lastPointer_), 0, 1, false});
            }
            return 0;
        case WM_MOUSELEAVE: sendMouseLeft(); return 0;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(h, &pt);
            UINT lines = 3;
            SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
            if (lines == WHEEL_PAGESCROLL || lines == 0) lines = 3;
            const double notches = double(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
            const Point p{pt.x / scale_, pt.y / scale_};
            if (msg == WM_MOUSEWHEEL) sendWheel(p, 0.0, notches * lines, currentModifiers(), false);
            else sendWheel(p, -notches * lines, 0.0, currentModifiers(), false);
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                const bool hand = hover_ && hover_->handCursor;
                SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(hand ? IDC_HAND : IDC_ARROW)));
                return TRUE;
            }
            break;
        case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            KeyEvent e;
            e.modifiers = currentModifiers();
            switch (wParam) {
                case VK_SPACE: e.key = Key::Space; break;
                case VK_RETURN: e.key = Key::Return; break;
                case VK_ESCAPE: e.key = Key::Escape; break;
                case VK_HOME: e.key = Key::Home; break;
                case VK_LEFT: e.key = Key::Left; break;
                case VK_RIGHT: e.key = Key::Right; break;
                case VK_UP: e.key = Key::Up; break;
                case VK_DOWN: e.key = Key::Down; break;
                default:
                    if (wParam >= 'A' && wParam <= 'Z') e.character = char32_t(wParam - 'A' + 'a');
                    break;
            }
            if (sendKey(e)) return 0;
            // Keys the editor does not use go to the host (its transport, shortcuts).
            if (HWND parent = GetParent(h)) return SendMessageW(parent, msg, wParam, lParam);
            break;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP:
        case WM_CHAR:
            if (HWND parent = GetParent(h)) return SendMessageW(parent, msg, wParam, lParam);
            break;
        case WM_DROPFILES: {
            auto drop = reinterpret_cast<HDROP>(wParam);
            wchar_t file[MAX_PATH * 4];
            if (DragQueryFileW(drop, 0, file, UINT(std::size(file))) && onDropFile) {
                const std::string path = ttr::narrow(file);
                if (!acceptsDropFile || acceptsDropFile(path)) onDropFile(path);
            }
            DragFinish(drop);
            return 0;
        }
        default: break;
    }
    return DefWindowProcW(h, msg, WPARAM(wParam), LPARAM(lParam));
}

}  // namespace ttr::win
