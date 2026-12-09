#include "ui/win/Gfx.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite_1.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <tuple>

#include "core/Platform.h"

namespace ttr::win {

namespace {

template <class T>
void release(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

std::wstring wide(const std::string& s) { return ttr::widen(s); }

// The UI typeface: Segoe UI Variable (Windows 11) or Segoe UI, with tabular digits where the Mac uses the
// monospaced-digit system font.
const wchar_t* familyName() {
    static const wchar_t* name = [] {
        IDWriteFontCollection* fonts = nullptr;
        const wchar_t* chosen = L"Segoe UI";
        if (SUCCEEDED(dwriteFactory()->GetSystemFontCollection(&fonts, FALSE)) && fonts) {
            UINT32 index = 0;
            BOOL exists = FALSE;
            if (SUCCEEDED(fonts->FindFamilyName(L"Segoe UI Variable Text", &index, &exists)) && exists) chosen = L"Segoe UI Variable Text";
            fonts->Release();
        }
        return chosen;
    }();
    return name;
}

struct FormatCache {
    std::mutex mutex;
    std::map<std::tuple<int, int>, IDWriteTextFormat*> formats;
    IDWriteTypography* tabular = nullptr;
};

FormatCache& formatCache() {
    static FormatCache* cache = new FormatCache;  // lives as long as the process (DirectWrite objects are cheap)
    return *cache;
}

IDWriteTextFormat* textFormat(const Font& f) {
    FormatCache& c = formatCache();
    std::lock_guard<std::mutex> guard(c.mutex);
    const auto key = std::make_tuple(int(std::lround(f.size * 100)), int(f.weight));
    auto it = c.formats.find(key);
    if (it != c.formats.end()) return it->second;
    IDWriteTextFormat* format = nullptr;
    dwriteFactory()->CreateTextFormat(familyName(), nullptr, DWRITE_FONT_WEIGHT(int(f.weight)), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                      float(f.size), L"en-us", &format);
    if (format) {
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    }
    c.formats[key] = format;
    return format;
}

IDWriteTypography* tabularTypography() {
    FormatCache& c = formatCache();
    std::lock_guard<std::mutex> guard(c.mutex);
    if (!c.tabular && SUCCEEDED(dwriteFactory()->CreateTypography(&c.tabular)) && c.tabular)
        c.tabular->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1});
    return c.tabular;
}

DWRITE_TEXT_ALIGNMENT dwAlign(Align a) {
    return a == Align::Center ? DWRITE_TEXT_ALIGNMENT_CENTER : a == Align::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING;
}

// A one-line (or wrapped) layout with the font's features and the letter spacing applied.
IDWriteTextLayout* makeLayout(const std::wstring& text, const Font& f, double width, double height, Align a, double kern, bool wrap) {
    IDWriteTextFormat* format = textFormat(f);
    if (!format) return nullptr;
    IDWriteTextLayout* layout = nullptr;
    if (FAILED(dwriteFactory()->CreateTextLayout(text.c_str(), UINT32(text.size()), format, float(std::max(0.0, width)), float(std::max(0.0, height)), &layout)))
        return nullptr;
    const DWRITE_TEXT_RANGE all{0, UINT32(text.size())};
    layout->SetTextAlignment(dwAlign(a));
    layout->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    if (f.tabular)
        if (IDWriteTypography* t = tabularTypography()) layout->SetTypography(t, all);
    if (kern != 0.0) {
        IDWriteTextLayout1* layout1 = nullptr;
        if (SUCCEEDED(layout->QueryInterface(__uuidof(IDWriteTextLayout1), reinterpret_cast<void**>(&layout1))) && layout1) {
            layout1->SetCharacterSpacing(0.0f, float(kern), 0.0f, all);
            layout1->Release();
        }
    }
    return layout;
}

double layoutWidth(IDWriteTextLayout* layout) {
    DWRITE_TEXT_METRICS m{};
    if (!layout || FAILED(layout->GetMetrics(&m))) return 0.0;
    return m.widthIncludingTrailingWhitespace;
}

// Height of one line of `f` (ascent + descent, like the Cocoa helper's ascender - descender).
double lineHeight(const Font& f) {
    static std::mutex mutex;
    static std::map<int, double> ratios;  // per weight: (ascent + descent) / em
    std::lock_guard<std::mutex> guard(mutex);
    auto it = ratios.find(int(f.weight));
    if (it == ratios.end()) {
        double ratio = 1.33;
        IDWriteFontCollection* fonts = nullptr;
        if (SUCCEEDED(dwriteFactory()->GetSystemFontCollection(&fonts, FALSE)) && fonts) {
            UINT32 index = 0;
            BOOL exists = FALSE;
            IDWriteFontFamily* family = nullptr;
            IDWriteFont* font = nullptr;
            if (SUCCEEDED(fonts->FindFamilyName(familyName(), &index, &exists)) && exists && SUCCEEDED(fonts->GetFontFamily(index, &family)) &&
                SUCCEEDED(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT(int(f.weight)), DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font))) {
                DWRITE_FONT_METRICS m{};
                font->GetMetrics(&m);
                if (m.designUnitsPerEm) ratio = double(m.ascent + m.descent) / m.designUnitsPerEm;
            }
            release(font);
            release(family);
            fonts->Release();
        }
        it = ratios.emplace(int(f.weight), ratio).first;
    }
    return std::ceil(f.size * it->second);
}

}  // namespace

// ============================================================ factories

ID2D1Factory* d2dFactory() {
    static ID2D1Factory* factory = [] {
        ID2D1Factory* f = nullptr;
        D2D1_FACTORY_OPTIONS options{};
        D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory), &options, reinterpret_cast<void**>(&f));
        return f;
    }();
    return factory;
}

IDWriteFactory* dwriteFactory() {
    static IDWriteFactory* factory = [] {
        IDWriteFactory* f = nullptr;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&f));
        return f;
    }();
    return factory;
}

// ============================================================ Path

void Path::moveTo(double x, double y) { ops_.push_back({Op::Move, {x, y}}); }
void Path::lineTo(double x, double y) { ops_.push_back({Op::Line, {x, y}}); }
void Path::curveTo(double x1, double y1, double x2, double y2, double x, double y) { ops_.push_back({Op::Curve, {x1, y1, x2, y2, x, y}}); }
void Path::close() { ops_.push_back({Op::Close, {}}); }

namespace {

ID2D1PathGeometry* buildGeometry(const Path& p, bool filled, bool evenOdd) {
    ID2D1PathGeometry* geo = nullptr;
    if (FAILED(d2dFactory()->CreatePathGeometry(&geo)) || !geo) return nullptr;
    ID2D1GeometrySink* sink = nullptr;
    if (FAILED(geo->Open(&sink)) || !sink) { geo->Release(); return nullptr; }
    sink->SetFillMode(evenOdd ? D2D1_FILL_MODE_ALTERNATE : D2D1_FILL_MODE_WINDING);
    bool open = false;
    D2D1_POINT_2F start{}, cur{};
    const D2D1_FIGURE_BEGIN begin = filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW;
    for (const Path::Op& op : p.ops()) {
        switch (op.kind) {
            case Path::Op::Move:
                if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
                start = cur = D2D1::Point2F(float(op.v[0]), float(op.v[1]));
                sink->BeginFigure(start, begin);
                open = true;
                break;
            case Path::Op::Line:
                if (!open) { sink->BeginFigure(cur, begin); start = cur; open = true; }
                cur = D2D1::Point2F(float(op.v[0]), float(op.v[1]));
                sink->AddLine(cur);
                break;
            case Path::Op::Curve:
                if (!open) { sink->BeginFigure(cur, begin); start = cur; open = true; }
                sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(float(op.v[0]), float(op.v[1])), D2D1::Point2F(float(op.v[2]), float(op.v[3])),
                                                    D2D1::Point2F(float(op.v[4]), float(op.v[5]))));
                cur = D2D1::Point2F(float(op.v[4]), float(op.v[5]));
                break;
            case Path::Op::Close:
                if (open) sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                open = false;
                cur = start;
                break;
        }
    }
    if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    sink->Release();
    return geo;
}

ID2D1StrokeStyle* strokeStyle(bool roundCaps, const std::vector<float>& dashes) {
    static ID2D1StrokeStyle* round = nullptr;
    static ID2D1StrokeStyle* flat = nullptr;
    if (dashes.empty()) {
        ID2D1StrokeStyle*& slot = roundCaps ? round : flat;
        if (!slot) {
            const D2D1_CAP_STYLE cap = roundCaps ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_FLAT;
            d2dFactory()->CreateStrokeStyle(D2D1::StrokeStyleProperties(cap, cap, cap, roundCaps ? D2D1_LINE_JOIN_ROUND : D2D1_LINE_JOIN_MITER), nullptr, 0, &slot);
        }
        if (slot) slot->AddRef();
        return slot;
    }
    ID2D1StrokeStyle* style = nullptr;
    d2dFactory()->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_ROUND,
                                                                10.0f, D2D1_DASH_STYLE_CUSTOM, 0.0f),
                                    dashes.data(), UINT32(dashes.size()), &style);
    return style;
}

}  // namespace

// ============================================================ Gfx

Gfx::Gfx(ID2D1RenderTarget* target) : rt_(target) { applyTransform(); }

Gfx::~Gfx() {
    while (opacityDepth_ > 0) popOpacity();
    release(brush_);
}

ID2D1SolidColorBrush* Gfx::brush(Color c) {
    const D2D1_COLOR_F color = D2D1::ColorF(c.r, c.g, c.b, c.a);
    if (!brush_) rt_->CreateSolidColorBrush(color, &brush_);
    else brush_->SetColor(color);
    return brush_;
}

void Gfx::applyTransform() { rt_->SetTransform(D2D1::Matrix3x2F::Translation(float(ox_), float(oy_))); }
void Gfx::translate(double dx, double dy) { ox_ += dx; oy_ += dy; applyTransform(); }
void Gfx::setOrigin(Point p) { ox_ = p.x; oy_ = p.y; applyTransform(); }

static D2D1_RECT_F rectF(const Rect& r) { return D2D1::RectF(float(r.x), float(r.y), float(r.x + r.w), float(r.y + r.h)); }

void Gfx::fillRect(const Rect& r, Color c) {
    if (r.w <= 0 || r.h <= 0) return;
    rt_->FillRectangle(rectF(r), brush(c));
}

void Gfx::fillRounded(const Rect& r, double radius, Color c) {
    if (r.w <= 0 || r.h <= 0) return;
    const float rad = float(std::min({radius, r.w / 2, r.h / 2}));
    rt_->FillRoundedRectangle(D2D1::RoundedRect(rectF(r), rad, rad), brush(c));
}

void Gfx::strokeRounded(const Rect& r, double radius, Color c, double width) {
    const Rect in = r.inset(width / 2, width / 2);
    if (in.w <= 0 || in.h <= 0) return;
    const float rad = float(std::min({radius, in.w / 2, in.h / 2}));
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(rectF(in), rad, rad), brush(c), float(width));
}

void Gfx::fillEllipse(const Rect& r, Color c) {
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(r.midX()), float(r.midY())), float(r.w / 2), float(r.h / 2)), brush(c));
}

void Gfx::strokeEllipse(const Rect& r, Color c, double width) {
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(float(r.midX()), float(r.midY())), float(r.w / 2), float(r.h / 2)), brush(c), float(width));
}

void Gfx::line(double x0, double y0, double x1, double y1, Color c, double width, bool roundCaps) {
    ID2D1StrokeStyle* style = strokeStyle(roundCaps, {});
    rt_->DrawLine(D2D1::Point2F(float(x0), float(y0)), D2D1::Point2F(float(x1), float(y1)), brush(c), float(width), style);
    release(style);
}

void Gfx::fillPath(const Path& p, Color c, bool evenOdd) {
    if (p.empty()) return;
    ID2D1PathGeometry* geo = buildGeometry(p, true, evenOdd);
    if (!geo) return;
    rt_->FillGeometry(geo, brush(c));
    geo->Release();
}

void Gfx::strokePath(const Path& p, Color c, double width, bool roundCaps, const std::vector<float>& dashes) {
    if (p.empty()) return;
    ID2D1PathGeometry* geo = buildGeometry(p, false, false);
    if (!geo) return;
    std::vector<float> scaled;  // D2D dash lengths are in stroke widths, Cocoa's in points
    for (float d : dashes) scaled.push_back(d / float(width));
    ID2D1StrokeStyle* style = strokeStyle(roundCaps, scaled);
    rt_->DrawGeometry(geo, brush(c), float(width), style);
    release(style);
    geo->Release();
}

void Gfx::text(const std::string& utf8, const Rect& r, const Font& f, Color c, Align a, double kern, Trim trim) {
    if (utf8.empty() || r.w <= 0) return;
    std::wstring w = wide(utf8);
    IDWriteTextLayout* layout = makeLayout(w, f, r.w, 1000.0, a, kern, false);
    if (!layout) return;
    if (trim == Trim::Middle && layoutWidth(layout) > r.w && w.size() > 3) {  // "/Users/me/…/Song.mid"
        size_t keep = w.size() - 1;
        while (keep > 2) {
            const std::wstring candidate = w.substr(0, keep / 2) + L"…" + w.substr(w.size() - (keep - keep / 2));
            IDWriteTextLayout* trial = makeLayout(candidate, f, r.w, 1000.0, a, kern, false);
            const bool fits = trial && layoutWidth(trial) <= r.w;
            if (fits) { layout->Release(); layout = trial; break; }
            if (trial) trial->Release();
            --keep;
        }
    }
    const double h = lineHeight(f);
    const double y = r.y + std::floor((r.h - h) / 2.0);
    DWRITE_LINE_METRICS line{};
    UINT32 lines = 0;
    layout->GetLineMetrics(&line, 1, &lines);
    const double baselineShift = (h - line.height) / 2.0;  // DirectWrite's line box includes the line gap
    pushClip(r);
    rt_->DrawTextLayout(D2D1::Point2F(float(r.x), float(y + baselineShift)), layout, brush(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
    popClip();
    layout->Release();
}

void Gfx::textWrapped(const std::string& utf8, const Rect& r, const Font& f, Color c, Align a, bool underline) {
    if (utf8.empty() || r.w <= 0) return;
    const std::wstring w = wide(utf8);
    IDWriteTextLayout* layout = makeLayout(w, f, r.w, r.h, a, 0.0, true);
    if (!layout) return;
    if (underline) layout->SetUnderline(TRUE, {0, UINT32(w.size())});
    pushClip(r);
    rt_->DrawTextLayout(D2D1::Point2F(float(r.x), float(r.y)), layout, brush(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
    popClip();
    layout->Release();
}

double Gfx::textWidth(const std::string& utf8, const Font& f, double kern) { return measureText(utf8, f, kern); }

double Gfx::wrappedHeight(const std::string& utf8, double width, const Font& f) {
    const std::wstring w = wide(utf8);
    IDWriteTextLayout* layout = makeLayout(w, f, width, 10000.0, Align::Left, 0.0, true);
    DWRITE_TEXT_METRICS m{};
    if (layout) layout->GetMetrics(&m);
    release(layout);
    return std::ceil(m.height);
}

double measureText(const std::string& utf8, const Font& f, double kern) {
    if (utf8.empty()) return 0.0;
    IDWriteTextLayout* layout = makeLayout(wide(utf8), f, 100000.0, 1000.0, Align::Left, kern, false);
    const double w = layoutWidth(layout);
    release(layout);
    return std::ceil(w);
}

void Gfx::pushClip(const Rect& r) { rt_->PushAxisAlignedClip(rectF(r), D2D1_ANTIALIAS_MODE_ALIASED); }
void Gfx::popClip() { rt_->PopAxisAlignedClip(); }

void Gfx::pushOpacity(double alpha) {
    ID2D1Layer* layer = nullptr;
    rt_->CreateLayer(nullptr, &layer);
    D2D1_LAYER_PARAMETERS params = D2D1::LayerParameters();
    params.opacity = float(alpha);
    rt_->PushLayer(params, layer);
    release(layer);
    ++opacityDepth_;
}

void Gfx::popOpacity() {
    if (opacityDepth_ == 0) return;
    rt_->PopLayer();
    --opacityDepth_;
}

}  // namespace ttr::win
