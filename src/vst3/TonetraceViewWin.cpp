// IPlugView for Windows: a child HWND with the Direct2D editor (ui/win/MainView) inside the host's window. VST3 sizes on
// Windows are physical pixels; the editor works in DIPs and the stored window size (UiSettings) too, so a project
// opens with the same editor size on a 100 % and a 200 % display.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "pluginterfaces/gui/iplugview.h"
#include "ui/win/MainView.h"
#include "vst3/TonetraceView.h"

using namespace Steinberg;

namespace ttr {

namespace {
double systemScale() {
    const UINT dpi = GetDpiForSystem();
    return dpi > 0 ? dpi / 96.0 : 1.0;
}
win::Host* hostOf(void* p) { return static_cast<win::Host*>(p); }
int32 toPixels(double dips, double scale) { return int32(std::lround(dips * scale)); }
}  // namespace

TonetraceView::TonetraceView() : CPluginView(nullptr) {
    const double s = systemScale();
    setRect(ViewRect(0, 0, toPixels(win::kDefaultWidth, s), toPixels(win::kDefaultHeight, s)));
}

TonetraceView::~TonetraceView() {
    if (winHost_) removed();
}

double TonetraceView::scale() const {
    if (attachedScale_ > 0.0) return attachedScale_;
    return systemScale();
}

void TonetraceView::setInitialSize(int width, int height) {
    const double s = scale();
    ViewRect r(0, 0, toPixels(width, s), toPixels(height, s));
    checkSizeConstraint(&r);
    setRect(r);
}

tresult PLUGIN_API TonetraceView::isPlatformTypeSupported(FIDString type) {
    return type && std::strcmp(type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API TonetraceView::attached(void* parent, FIDString type) {
    if (!parent || !bridge_ || isPlatformTypeSupported(type) != kResultTrue) return kResultFalse;
    if (winHost_) removed();
    // The size from setInitialSize assumed the system DPI; the host's window may sit on another monitor.
    const double logicalW = (getRect().right - getRect().left) / scale(), logicalH = (getRect().bottom - getRect().top) / scale();
    const UINT parentDpi = GetDpiForWindow(static_cast<HWND>(parent));
    attachedScale_ = parentDpi > 0 ? parentDpi / 96.0 : systemScale();
    ViewRect r(0, 0, toPixels(logicalW, attachedScale_), toPixels(logicalH, attachedScale_));
    checkSizeConstraint(&r);
    setRect(r);
    auto view = std::make_unique<win::MainView>(bridge_);
    win::MainView* main = view.get();
    auto* host = new win::Host(std::move(view));
    if (!host->attachToWindow(static_cast<HWND>(parent), r.right - r.left, r.bottom - r.top)) {
        delete host;
        attachedScale_ = 0.0;
        return kResultFalse;
    }
    attachedScale_ = host->scale();
    winHost_ = host;
    main->attached();
    systemWindow = parent;
    if (plugFrame) resizeFromPlugin(int(std::lround(logicalW)), int(std::lround(logicalH)));
    return kResultOk;
}

tresult PLUGIN_API TonetraceView::removed() {
    if (win::Host* host = hostOf(winHost_)) {
        if (auto* main = dynamic_cast<win::MainView*>(host->root())) main->shutdown();
        host->detachFromWindow();
        delete host;
    }
    winHost_ = nullptr;
    systemWindow = nullptr;
    return kResultOk;
}

tresult PLUGIN_API TonetraceView::onSize(ViewRect* newSize) {
    if (!newSize) return kResultFalse;
    ViewRect r = *newSize;
    checkSizeConstraint(&r);
    setRect(r);
    if (win::Host* host = hostOf(winHost_)) host->setPixelSize(r.right - r.left, r.bottom - r.top);
    if (bridge_) {  // the window size is part of the editor state, in DIPs
        UiSettings ui = bridge_->uiSettings();
        ui.width = int(std::lround((r.right - r.left) / scale()));
        ui.height = int(std::lround((r.bottom - r.top) / scale()));
        bridge_->storeUiSettings(ui);
    }
    return kResultOk;
}

tresult PLUGIN_API TonetraceView::checkSizeConstraint(ViewRect* rect) {
    if (!rect) return kResultFalse;
    const double s = scale();
    rect->right = rect->left + std::max<int32>(rect->right - rect->left, toPixels(win::kMinimumWidth, s));
    rect->bottom = rect->top + std::max<int32>(rect->bottom - rect->top, toPixels(win::kMinimumHeight, s));
    return kResultTrue;
}

// `width` x `height` in DIPs (the editor's units).
void TonetraceView::resizeFromPlugin(int width, int height) {
    if (!plugFrame || isResizing_) return;
    isResizing_ = true;
    const double s = scale();
    ViewRect r(0, 0, toPixels(width, s), toPixels(height, s));
    checkSizeConstraint(&r);
    if (plugFrame->resizeView(this, &r) == kResultTrue) setRect(r);
    isResizing_ = false;
}

}  // namespace ttr
