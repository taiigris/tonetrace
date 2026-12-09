// The waveform lane and the piano roll of the Windows editor (ports of TTRWaveLane.mm and TTRPianoRoll.mm), sharing
// one TTRTimeline (zoom, scroll, row height) with the main view.
#pragma once
#include <functional>
#include <memory>

#include "core/Mixer.h"
#include "core/TonetraceKernel.h"
#include "core/Types.h"
#include "ui/TTRTimeline.h"
#include "ui/win/View.h"

namespace ttr::win {

constexpr double kKeyboardWidth = 80.0;  // left gutter shared with the piano roll's keyboard
constexpr double kRulerHeight = 28.0;

class WaveLane : public View {
public:
    explicit WaveLane(std::shared_ptr<TTRTimeline> timeline) : tl_(std::move(timeline)) {}
    std::function<void(double)> onSeek;
    std::function<bool(const WheelEvent&, double noteAreaX)> onWheel;
    void update(DocumentPtr doc, const RecordingView& recording, bool isRecording, double playhead);
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseDragged(const MouseEvent& e) override;
    void mouseUp(const MouseEvent& e) override;
    bool wheel(const WheelEvent& e) override;

private:
    double noteX(double sec) const { return kKeyboardWidth + tl_->xForTime(sec); }
    void seekAt(Point p);
    void drawBars(Gfx& g, const Rect& wave);
    void drawRuler(Gfx& g, const Rect& ruler);
    std::shared_ptr<TTRTimeline> tl_;
    DocumentPtr doc_;
    RecordingView rec_{};
    bool isRecording_ = false;
    double playhead_ = 0.0;
    bool seeking_ = false;
};

class PianoRoll : public View {
public:
    explicit PianoRoll(std::shared_ptr<TTRTimeline> timeline) : tl_(std::move(timeline)) {}
    std::function<void(double)> onSeek;
    std::function<bool(const WheelEvent&, double noteAreaX)> onWheel;
    void update(DocumentPtr doc, const MixerState& mixer, double playhead);
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    void mouseDragged(const MouseEvent& e) override;
    void mouseMoved(const MouseEvent& e) override;
    void mouseExited() override;
    bool wantsMouseMoved() const override { return true; }
    bool wheel(const WheelEvent& e) override;
    // Tests and screenshots: where the pointer hovers (null: nowhere).
    void setHover(const Point* p);
    int hoveredNote() const { return hovered_; }

private:
    double yForPitch(int pitch) const { return (kMaxNote - pitch) * tl_->rowH - tl_->scrollY; }
    double noteX(double sec) const { return kKeyboardWidth + tl_->xForTime(sec); }
    int drawNotes(Gfx& g, const Rect& b);
    void drawKeyboard(Gfx& g, const Rect& b);
    void drawHoverLabel(Gfx& g, int index);
    std::shared_ptr<TTRTimeline> tl_;
    DocumentPtr doc_;
    MixerState mixer_;
    double playhead_ = 0.0;
    Point hover_;
    bool hasHover_ = false;
    int hovered_ = -1;
};

}  // namespace ttr::win
