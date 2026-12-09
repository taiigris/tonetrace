#include "ui/win/Widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "ui/win/Theme.h"

namespace ttr::win {

namespace {
constexpr double kDragThreshold = 5.0;
constexpr uint32_t kWarning = 0xE08A2E;
constexpr double kPi = 3.14159265358979323846;
}  // namespace

// ============================================================ GlyphButton

GlyphButton::GlyphButton(Glyph g, std::string t) : glyph(g), title(std::move(t)) {}

void GlyphButton::setOn(bool on) {
    if (on != isOn || (on && glyph == Glyph::Record)) setNeedsDisplay();  // the record dot keeps pulsing
    isOn = on;
}
void GlyphButton::setEnabled(bool enabled) {
    if (enabled != isEnabled) { isEnabled = enabled; setNeedsDisplay(); }
}
void GlyphButton::setTitle(const std::string& t) {
    if (t != title) { title = t; setNeedsDisplay(); }
}

void GlyphButton::mouseEntered() { hover_ = true; setNeedsDisplay(); }
void GlyphButton::mouseExited() { hover_ = false; pressed_ = false; setNeedsDisplay(); }
void GlyphButton::mouseDown(const MouseEvent&) {
    if (isEnabled) { pressed_ = true; setNeedsDisplay(); }
}
void GlyphButton::mouseUp(const MouseEvent& e) {
    const bool fire = pressed_ && isEnabled && bounds().contains(e.at);
    pressed_ = false;
    setNeedsDisplay();
    if (fire && onClick) onClick();
}

void GlyphButton::drawGlyph(Gfx& g, const Rect& r, Color c) {
    const double cx = r.midX(), cy = r.midY();
    Path p;
    const double lw = 1.6;
    switch (glyph) {
        case Glyph::Rewind:
            g.fillRect({cx - 6, cy - 6, 2, 12}, c);
            p.moveTo(cx + 6, cy - 6);
            p.lineTo(cx - 3, cy);
            p.lineTo(cx + 6, cy + 6);
            p.close();
            g.fillPath(p, c);
            break;
        case Glyph::Play:
            if (isOn) {
                g.fillRounded({cx - 6, cy - 7, 4, 14}, 1, c);
                g.fillRounded({cx + 2, cy - 7, 4, 14}, 1, c);
            } else {
                p.moveTo(cx - 5, cy - 7);
                p.lineTo(cx + 7, cy);
                p.lineTo(cx - 5, cy + 7);
                p.close();
                g.fillPath(p, c);
            }
            break;
        case Glyph::Record: {
            const double pulse = isOn ? 0.55 + 0.45 * (0.5 + 0.5 * std::sin(nowSeconds() * 5.0)) : 1.0;
            const Color dot = isOn ? kRecord() : hex(0x6B2430);
            g.fillEllipse({cx - 6, cy - 6, 12, 12}, {dot.r, dot.g, dot.b, float(pulse)});
            break;
        }
        case Glyph::Follow:
            g.line(cx - 7, cy - 7, cx - 7, cy + 7, c, lw);
            g.line(cx + 7, cy - 7, cx + 7, cy + 7, c, lw);
            g.line(cx, cy - 5, cx, cy + 6, c, lw);
            g.line(cx - 3, cy - 5, cx + 3, cy - 5, c, lw);
            break;
        case Glyph::Trash:
            g.line(cx - 6, cy - 4, cx + 6, cy - 4, c, lw);
            g.line(cx - 2, cy - 6, cx + 2, cy - 6, c, lw);
            p.moveTo(cx - 5, cy - 3);
            p.lineTo(cx - 4, cy + 7);
            p.lineTo(cx + 4, cy + 7);
            p.lineTo(cx + 5, cy - 3);
            g.strokePath(p, c, lw);
            break;
        case Glyph::Options:
            for (int i = 0; i < 3; ++i) {
                const double y = cy - 5 + i * 5, knob = cx + (i == 1 ? 3 : -3);
                g.line(cx - 7, y, cx + 7, y, c, lw);
                g.fillEllipse({knob - 2, y - 2, 4, 4}, c);
            }
            break;
        case Glyph::Speaker:
            p.moveTo(cx - 7, cy - 2);
            p.lineTo(cx - 4, cy - 2);
            p.lineTo(cx, cy - 6);
            p.lineTo(cx, cy + 6);
            p.lineTo(cx - 4, cy + 2);
            p.lineTo(cx - 7, cy + 2);
            p.close();
            g.fillPath(p, c);
            if (isOn) {
                g.line(cx + 3, cy - 3, cx + 8, cy + 3, c, lw);
                g.line(cx + 8, cy - 3, cx + 3, cy + 3, c, lw);
            } else {
                Path wave;  // arc of radius 5 around (cx + 1, cy), -45..45 degrees
                const double r0 = 5, a0 = -kPi / 4, a1 = kPi / 4;
                for (int i = 0; i <= 12; ++i) {
                    const double a = a0 + (a1 - a0) * i / 12.0;
                    i == 0 ? wave.moveTo(cx + 1 + r0 * std::cos(a), cy + r0 * std::sin(a)) : wave.lineTo(cx + 1 + r0 * std::cos(a), cy + r0 * std::sin(a));
                }
                g.strokePath(wave, c, 1.4);
            }
            break;
        case Glyph::Folder:
            p.moveTo(cx - 7, cy - 5);
            p.lineTo(cx - 2, cy - 5);
            p.lineTo(cx, cy - 3);
            p.lineTo(cx + 7, cy - 3);
            p.lineTo(cx + 7, cy + 6);
            p.lineTo(cx - 7, cy + 6);
            p.close();
            g.strokePath(p, c, lw);
            break;
        case Glyph::Download:
            g.line(cx, cy - 7, cx, cy + 3, c, lw);
            p.moveTo(cx - 4, cy - 1);
            p.lineTo(cx, cy + 3);
            p.lineTo(cx + 4, cy - 1);
            g.strokePath(p, c, lw);
            g.line(cx - 7, cy + 7, cx + 7, cy + 7, c, lw);
            break;
    }
}

void GlyphButton::draw(Gfx& g) {
    const Rect b = bounds();
    if (!isEnabled) g.pushOpacity(0.38);
    Color fill = hover_ ? kHover() : kPanelRaised();
    Color fg = hover_ ? kText() : hex(0xC9CDD3);
    if (isOn && glyph != Glyph::Record && glyph != Glyph::Play) { fill = kAccentTint(); fg = kAccent(); }
    if (isOn && isWarning) { fill = hex(kWarning, 0.28); fg = hex(0xFFB35C); }
    if (pressed_) fill = blend(fill, hex(0x000000, fill.a), 0.2);
    g.fillRounded(b, kRadius, fill);
    if (isAccent) g.strokeRounded(b, kRadius, hex(0x5B8CFF), 1.5);
    if (isAccent) fg = hex(0x9DB8FF);
    if (title.empty()) {
        drawGlyph(g, b, fg);
    } else {
        const Font font = uiFont(13, Weight::Semibold);
        const double textW = g.textWidth(title, font, 0.4), groupW = 18 + 8 + textW;
        const double x0 = std::floor((b.w - groupW) / 2.0);
        drawGlyph(g, {x0, 0, 18, b.h}, fg);
        g.text(title, {x0 + 26, 0, textW + 2, b.h}, font, fg, Align::Left, 0.4);
    }
    if (!isEnabled) g.popOpacity();
}

// ============================================================ DragButton

void DragButton::mouseDown(const MouseEvent& e) {
    down_ = e.at;
    armed_ = true;
    GlyphButton::mouseDown(e);
}

void DragButton::mouseDragged(const MouseEvent& e) {
    if (!armed_ || !isEnabled) return;
    if (std::hypot(e.at.x - down_.x, e.at.y - down_.y) < kDragThreshold) return;
    armed_ = false;
    pressed_ = false;
    hover_ = false;
    setNeedsDisplay();
    const std::string path = dragFileProvider ? dragFileProvider() : std::string();
    if (path.empty()) return;
    Host* h = host();
    const bool dropped = h && h->dragFile(path);
    if (onDragEnded) onDragEnded(path, dropped);
}

void DragButton::mouseUp(const MouseEvent& e) {
    armed_ = false;
    GlyphButton::mouseUp(e);
}

// ============================================================ LineSlider

void LineSlider::setValue(double v) {
    const double clamped = std::clamp(std::isfinite(v) ? v : 0.0, 0.0, 1.0);
    if (clamped != value) { value = clamped; setNeedsDisplay(); }
}

double LineSlider::labelWidth(const std::string& label) const {
    return label.empty() ? 0 : measureText(label, uiFont(11, Weight::Semibold), 1.0) + 12;
}

Rect LineSlider::trackRect() const {
    const Rect b = bounds();
    const double left = labelWidth(leftLabel), right = valueText ? 44 : labelWidth(rightLabel);
    return {left + 6, std::floor(b.midY()) - 2, std::max(10.0, b.w - left - right - 12), 4};
}

void LineSlider::setFromPoint(Point p) {
    const Rect t = trackRect();
    setValue((p.x - t.x) / t.w);
    if (onChange) onChange(value);
}

void LineSlider::mouseDown(const MouseEvent& e) {
    if (e.clicks == 2) {
        if (onBeginEdit) onBeginEdit();
        setValue(defaultValue);
        if (onChange) onChange(value);
        if (onEndEdit) onEndEdit();
        return;
    }
    dragging_ = true;
    if (onBeginEdit) onBeginEdit();
    setFromPoint(e.at);
}
void LineSlider::mouseDragged(const MouseEvent& e) {
    if (dragging_) setFromPoint(e.at);
}
void LineSlider::mouseUp(const MouseEvent&) {
    if (!dragging_) return;
    dragging_ = false;
    if (onEndEdit) onEndEdit();
}

void LineSlider::draw(Gfx& g) {
    const Rect b = bounds(), t = trackRect();
    const Font labelFont = uiFont(11, Weight::Semibold);
    if (!leftLabel.empty()) g.text(leftLabel, {0, 0, labelWidth(leftLabel), b.h}, labelFont, kDim(), Align::Right, 1.0);
    if (!rightLabel.empty() && !valueText) g.text(rightLabel, {t.maxX() + 6, 0, b.w - t.maxX() - 6, b.h}, labelFont, kDim(), Align::Left, 1.0);
    if (valueText) g.text(valueText(value), {t.maxX() + 6, 0, b.w - t.maxX() - 6, b.h}, monoFont(11), kDim(), Align::Right);
    g.fillRounded(t, 2, hex(0x2E3238));
    const uint32_t color = trackColor ? trackColor : 0x5B8CFF;
    const double x = t.x + value * t.w;
    g.fillRounded({t.x, t.y, x - t.x, t.h}, 2, hex(color));
    g.fillRounded({std::round(x) - 2, t.midY() - 8, 4, 16}, 1.5, hex(0xF2F4F7));
}

// ============================================================ Stepper

void Stepper::setValue(double v) {
    if (v != value) { value = v; setNeedsDisplay(); }
}

void Stepper::commit(double v) {
    const double clamped = std::clamp(std::round(v / step) * step, minValue, maxValue);
    if (clamped == value) return;
    setValue(clamped);
    if (onChange) onChange(clamped);
}

void Stepper::mouseDown(const MouseEvent& e) {
    if (e.at.x > frame().w - 22) {  // the arrows
        commit(value + (e.at.y < frame().h / 2 ? step : -step));
        return;
    }
    dragging_ = true;
    dragY_ = e.at.y;
    dragStart_ = value;
}
void Stepper::mouseDragged(const MouseEvent& e) {
    if (dragging_) commit(dragStart_ + std::round((dragY_ - e.at.y) / 4.0) * step);
}
void Stepper::mouseUp(const MouseEvent&) { dragging_ = false; }
bool Stepper::wheel(const WheelEvent& e) {
    if (e.dy != 0) commit(value + (e.dy > 0 ? step : -step));
    return true;
}

void Stepper::draw(Gfx& g) {
    const Rect b = bounds();
    g.fillRounded(b, kRadius, kPanelRaised());
    const Font titleFont = uiFont(11, Weight::Semibold);
    const double titleW = g.textWidth(title, titleFont, 1.2);
    g.text(title, {14, 0, titleW + 2, b.h}, titleFont, kDim(), Align::Left, 1.2);
    char text[32];
    std::snprintf(text, sizeof text, std::fabs(value - std::round(value)) < 0.05 ? "%.0f" : "%.1f", value);
    const double valueX = 14 + titleW + 10;
    g.text(text, {valueX, 0, std::max(0.0, b.w - valueX - 26), b.h}, monoFont(14, Weight::Medium), kText());
    const double ax = b.w - 16, ay = b.midY();
    Path up, down;
    up.moveTo(ax - 4, ay - 2); up.lineTo(ax, ay - 7); up.lineTo(ax + 4, ay - 2); up.close();
    down.moveTo(ax - 4, ay + 2); down.lineTo(ax, ay + 7); down.lineTo(ax + 4, ay + 2); down.close();
    g.fillPath(up, kDim());
    g.fillPath(down, kDim());
}

// ============================================================ Meter

void Meter::setLevel(float level) {
    const float target = std::isfinite(level) ? std::max(0.0f, level) : 0.0f;
    const float next = target > shown_ ? target : shown_ * 0.85f;  // fast attack, smooth fall
    if (std::fabs(next - shown_) > 1e-4f || (next == 0.0f) != (shown_ == 0.0f)) {
        shown_ = next < 1e-5f ? 0.0f : next;
        setNeedsDisplay();
    }
}

void Meter::draw(Gfx& g) {
    const Rect b = bounds();
    const int segments = std::max(8, int(b.w / 9.0));
    const double gap = 3, w = (b.w - gap * (segments - 1)) / segments;
    const float db = shown_ > 1e-5f ? 20.0f * std::log10(shown_) : -96.0f;
    const float lit = std::clamp((db + 48.0f) / 54.0f, 0.0f, 1.0f) * float(segments);  // -48 .. +6 dB
    for (int i = 0; i < segments; ++i) {
        const float pos = float(i) / float(segments - 1);
        const uint32_t color = pos > 0.9f ? 0xE5484D : pos > 0.75f ? 0xE5C14D : 0x5FBF6A;
        g.fillRounded({i * (w + gap), 0, w, b.h}, 1, hex(float(i) < lit ? color : 0x2B2E33));
    }
}

// ============================================================ Pill

void Pill::setText(const std::string& t) {
    if (t != text) { text = t; setNeedsDisplay(); }
}
void Pill::mouseEntered() { hover_ = onClick != nullptr; setNeedsDisplay(); }
void Pill::mouseExited() { hover_ = false; setNeedsDisplay(); }
void Pill::mouseDown(const MouseEvent&) {
    if (onClick) onClick();
}

void Pill::draw(Gfx& g) {
    constexpr double kCaretW = 16;
    const Rect b = bounds();
    g.fillRounded(b, kRadius, hover_ ? kHover() : kPanelRaised());
    if (onClick) g.strokeRounded(b, kRadius, kBorder());
    const Rect textRect{8, 0, b.w - 16 - (onClick ? kCaretW : 0), b.h};
    Font font = uiFont(12, Weight::Semibold);
    double kern = 1.0;
    if (g.textWidth(text, font, kern) > textRect.w) { font = uiFont(11, Weight::Semibold); kern = 0.4; }
    if (g.textWidth(text, font, kern) > textRect.w) { font = uiFont(10, Weight::Semibold); kern = 0.0; }
    g.text(text, textRect, font, hex(textColor ? textColor : 0xC9CDD3), Align::Center, kern);
    if (!onClick) return;
    const double cx = b.w - 8 - kCaretW / 2, cy = b.midY() + 1;
    Path caret;
    caret.moveTo(cx - 4, cy - 2);
    caret.lineTo(cx + 4, cy - 2);
    caret.lineTo(cx, cy + 3);
    caret.close();
    g.fillPath(caret, kDim());
}

// ============================================================ TextButton

void TextButton::mouseEntered() { hover_ = true; setNeedsDisplay(); }
void TextButton::mouseExited() { hover_ = false; pressed_ = false; setNeedsDisplay(); }
void TextButton::mouseDown(const MouseEvent&) { pressed_ = true; setNeedsDisplay(); }
void TextButton::mouseUp(const MouseEvent& e) {
    const bool fire = pressed_ && bounds().contains(e.at);
    pressed_ = false;
    setNeedsDisplay();
    if (fire && onClick) onClick();
}

void TextButton::draw(Gfx& g) {
    const Rect b = bounds();
    Color fill = hover_ ? kHover() : kPanelRaised();
    if (pressed_) fill = blend(fill, hex(0x000000), 0.2);
    g.fillRounded(b, kRadius, fill);
    g.strokeRounded(b, kRadius, kBorder(), 1.0);
    Font font = uiFont(12, Weight::Semibold);
    for (double size = 11; size >= 9 && g.textWidth(title, font) > b.w - 10; size -= 1) font = uiFont(size, Weight::Semibold);
    g.text(title, b, font, kText(), Align::Center);
}

// ============================================================ Link

void Link::mouseEntered() { hover_ = true; setNeedsDisplay(); }
void Link::mouseExited() { hover_ = false; setNeedsDisplay(); }
void Link::mouseUp(const MouseEvent& e) {
    if (bounds().contains(e.at) && onClick) onClick();
}
void Link::draw(Gfx& g) {
    const Rect b = bounds();
    const Font f = uiFont(12, Weight::Medium);
    const Color c = hover_ ? kText() : kAccent();
    g.text(title, b, f, c, Align::Center);
    if (hover_) {
        const double w = g.textWidth(title, f);
        g.fillRect({std::floor(b.midX() - w / 2), std::floor(b.midY() + 8), w, 1}, c);
    }
}

// ============================================================ ScrollBar

void ScrollBar::set(double content, double visible, double off) {
    if (content != contentLength || visible != visibleLength || off != offset) {
        contentLength = content;
        visibleLength = visible;
        offset = off;
        setNeedsDisplay();
    }
}

Rect ScrollBar::thumbRect() const {
    constexpr double kMinThumb = 24.0;
    const Rect b = bounds();
    const double content = std::max(contentLength, 1e-6), fraction = std::min(1.0, visibleLength / content);
    const double w = std::max(kMinThumb, std::floor(b.w * fraction));
    const double maxOffset = std::max(1e-9, content - visibleLength);
    const double x = (b.w - w) * std::clamp(offset / maxOffset, 0.0, 1.0);
    return {x, 2, w, b.h - 4};
}

void ScrollBar::scrollToThumbX(double x) {
    const Rect thumb = thumbRect();
    const double travel = std::max(1.0, frame().w - thumb.w), maxOffset = std::max(0.0, contentLength - visibleLength);
    offset = std::clamp(x / travel, 0.0, 1.0) * maxOffset;
    setNeedsDisplay();
    if (onScroll) onScroll(offset);
}

void ScrollBar::mouseDown(const MouseEvent& e) {
    const Rect thumb = thumbRect();
    dragging_ = true;
    grab_ = thumb.contains(e.at) ? e.at.x - thumb.x : thumb.w / 2;
    scrollToThumbX(e.at.x - grab_);
}
void ScrollBar::mouseDragged(const MouseEvent& e) {
    if (dragging_) scrollToThumbX(e.at.x - grab_);
}
void ScrollBar::mouseUp(const MouseEvent&) {
    dragging_ = false;
    setNeedsDisplay();
}

void ScrollBar::draw(Gfx& g) {
    const Rect b = bounds();
    g.fillRounded(b, b.h / 2, kBg());
    if (visibleLength >= contentLength) return;  // everything visible: only the track
    g.fillRounded(thumbRect(), (b.h - 4) / 2, dragging_ ? kAccent() : hex(0x3A3E44));
}

}  // namespace ttr::win
