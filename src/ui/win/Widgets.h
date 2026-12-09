// Controls of the Windows editor, each a port of its Cocoa twin (TTRWidgets.mm, TTRControls.mm): transport glyph
// buttons, the drag-out button, a line slider with end labels, the export-tempo stepper, a segmented meter, the pill,
// a plain text button, a text link and the horizontal scroll bar.
#pragma once
#include <functional>
#include <string>

#include "ui/win/View.h"

namespace ttr::win {

enum class Glyph { Rewind, Play, Record, Follow, Trash, Options, Speaker, Folder, Download };

// Square (or wide, with a title) flat button with a vector glyph.
class GlyphButton : public View {
public:
    GlyphButton(Glyph glyph, std::string title);
    Glyph glyph;
    std::string title;
    bool isOn = false;
    bool isEnabled = true;
    bool isAccent = false;   // outlined in the accent colour (the main action)
    bool isWarning = false;  // filled orange while on (MUTE)
    std::function<void()> onClick;

    void setOn(bool on);
    void setEnabled(bool enabled);
    void setTitle(const std::string& t);
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseUp(const MouseEvent& e) override;
    void mouseEntered() override;
    void mouseExited() override;

protected:
    void drawGlyph(Gfx& g, const Rect& r, Color c);
    bool hover_ = false, pressed_ = false;
};

// The same as a file drag source (Drag MIDI out): moving the pressed mouse starts a file drag.
class DragButton : public GlyphButton {
public:
    using GlyphButton::GlyphButton;
    std::function<std::string()> dragFileProvider;  // writes the file, returns its path (empty: nothing to drag)
    std::function<void(const std::string& path, bool dropped)> onDragEnded;
    void mouseDown(const MouseEvent& e) override;
    void mouseDragged(const MouseEvent& e) override;
    void mouseUp(const MouseEvent& e) override;

private:
    Point down_;
    bool armed_ = false;
};

// Horizontal slider 0..1 with optional end labels ("ORIG" ... "MIDI") or a value text right of it.
class LineSlider : public View {
public:
    double value = 0.0;
    double defaultValue = 0.0;  // double-click resets
    std::string leftLabel, rightLabel;
    std::function<std::string(double)> valueText;
    uint32_t trackColor = 0;  // filled part (0 = blue)
    std::function<void(double)> onChange;
    std::function<void()> onBeginEdit, onEndEdit;
    bool isDragging() const { return dragging_; }

    void setValue(double v);
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseDragged(const MouseEvent& e) override;
    void mouseUp(const MouseEvent& e) override;

private:
    double labelWidth(const std::string& label) const;
    Rect trackRect() const;
    void setFromPoint(Point p);
    bool dragging_ = false;
};

// "EXPORT TEMPO  140 ⇕": drag vertically, scroll, or click the arrows.
class Stepper : public View {
public:
    std::string title;
    double value = 120, minValue = 20, maxValue = 400, step = 1;
    std::function<void(double)> onChange;
    void setValue(double v);
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseDragged(const MouseEvent& e) override;
    void mouseUp(const MouseEvent& e) override;
    bool wheel(const WheelEvent& e) override;

private:
    void commit(double v);
    bool dragging_ = false;
    double dragY_ = 0, dragStart_ = 0;
};

// Segmented peak meter (green, yellow, red); `level` is linear peak 0..1+, decays smoothly.
class Meter : public View {
public:
    void setLevel(float level);
    float shown() const { return shown_; }
    void draw(Gfx& g) override;
    bool acceptsMouse() const override { return !toolTip.empty(); }

private:
    float shown_ = 0.0f;
};

// Rounded label ("MODEL: MEDIUM"); with onClick a button that opens a choice (hover, a small ▾ at the right).
class Pill : public View {
public:
    std::string text;
    uint32_t textColor = 0;
    std::function<void()> onClick;
    void setText(const std::string& t);
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseEntered() override;
    void mouseExited() override;

private:
    bool hover_ = false;
};

// Flat button with a centred title (diagnostics panel, About close button).
class TextButton : public View {
public:
    explicit TextButton(std::string title) : title(std::move(title)) {}
    std::string title;
    std::function<void()> onClick;
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseUp(const MouseEvent& e) override;
    void mouseEntered() override;
    void mouseExited() override;

private:
    bool hover_ = false, pressed_ = false;
};

// Underlined-on-hover text link (About).
class Link : public View {
public:
    explicit Link(std::string title) : title(std::move(title)) { handCursor = true; }
    std::string title;
    std::function<void()> onClick;
    void draw(Gfx& g) override;
    void mouseUp(const MouseEvent& e) override;
    void mouseEntered() override;
    void mouseExited() override;

private:
    bool hover_ = false;
};

// Horizontal scroll bar for the shared time window.
class ScrollBar : public View {
public:
    double contentLength = 1, visibleLength = 1, offset = 0;
    std::function<void(double)> onScroll;
    void set(double content, double visible, double off);
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseDragged(const MouseEvent& e) override;
    void mouseUp(const MouseEvent& e) override;

private:
    Rect thumbRect() const;
    void scrollToThumbX(double x);
    bool dragging_ = false;
    double grab_ = 0;
};

}  // namespace ttr::win
