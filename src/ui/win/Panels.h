// Sidebar strips and the overlays of the Windows editor (ports of TTRInstrumentStrip.mm, TTROverlays.mm, TTRAbout.mm
// and TTRInstrumentPicker.mm).
#pragma once
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "core/Diagnostics.h"
#include "core/Instruments.h"
#include "core/Mixer.h"
#include "ui/win/Widgets.h"

namespace ttr::win {

constexpr double kStripHeight = 112.0;

// Small square M / S toggle of a strip.
class StripToggle : public View {
public:
    std::string letter;
    bool isOn = false;
    uint32_t onColor = 0;
    std::function<void()> onClick;
    void setOn(bool on) {
        if (on != isOn) { isOn = on; setNeedsDisplay(); }
    }
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent&) override {
        if (onClick) onClick();
    }
};

// One instrument of the sidebar: chip, name, "618 notes · E1-G4", Mute / Solo, fader with dB, level meter.
class InstrumentStrip : public View {
public:
    explicit InstrumentStrip(int program);
    int program() const { return program_; }
    std::string info;
    bool isAudible = true;
    std::function<void(int program, InstrumentMix mix)> onMixChange;
    void setInfo(const std::string& text);
    void setAudible(bool audible);
    void setMix(const InstrumentMix& mix);  // ignored while the fader is dragged
    void setLevel(float level) { meter_->setLevel(level); }
    StripToggle* muteToggle() const { return mute_; }
    StripToggle* soloToggle() const { return solo_; }
    LineSlider* fader() const { return fader_; }
    void layout() override;
    void draw(Gfx& g) override;

private:
    void emit() {
        if (onMixChange) onMixChange(program_, mix_);
    }
    int program_;
    InstrumentMix mix_;
    std::string name_, chip_;
    uint32_t color_;
    StripToggle *mute_, *solo_;
    LineSlider* fader_;
    Meter* meter_;
};

// The scrolling container of the strips (clips them).
class StripList : public View {
public:
    StripList() { clipsChildren = true; }
    bool acceptsMouse() const override { return false; }
};

// One-line banner (info / warning / error) with a close button. Info and warnings fade after a while, errors stay.
class Banner : public View {
public:
    Banner() { setHidden(true); }
    void show(const std::string& text, NoticeLevel level);
    void hide() { setHidden(true); }
    bool isShowing() const { return !hidden(); }
    const std::string& text() const { return text_; }
    void tick();  // hides an info or warning banner after its time
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;

private:
    std::string text_;
    NoticeLevel level_ = NoticeLevel::Info;
    double hideAt_ = 0.0;
};

// Diagnostics overlay: version, host, load, overruns, worker lag, recording memory, frame time, last MIDI file.
class DiagnosticsPanel : public View {
public:
    DiagnosticsPanel();
    std::function<void()> onClose;
    std::function<void(const std::string&)> onMessage;
    void update(const DiagnosticsSnapshot& snapshot);
    std::string reportText() const;
    void copyReport();
    void saveReport();
    void openLogFolder();
    void layout() override;
    void setHidden(bool hidden) override;
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent&) override {}  // swallows clicks so nothing happens behind it
    bool wheel(const WheelEvent&) override { return true; }

private:
    Rect panelRect() const;
    DiagnosticsSnapshot snap_;
    std::vector<TextButton*> buttons_;
};

// About overlay: dimmed backdrop and a centred card with version, build, claim, copyright and two links.
class AboutPanel : public View {
public:
    AboutPanel();
    std::function<void()> onOpenDiagnostics, onOpenLogFolder;
    bool isShowing() const { return showing_; }
    void show();
    void dismiss();
    void tick();  // the 150 ms fade
    void layout() override;
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    bool keyDown(const KeyEvent& e) override;
    bool wheel(const WheelEvent&) override { return true; }

private:
    Rect cardRect() const;
    bool showing_ = false;
    double fadeFrom_ = 0.0, fadeTo_ = 0.0, fadeStart_ = 0.0;
    TextButton* close_;
    Link *diagnostics_, *log_;
};

// Overlay that chooses the instruments: the 35 the model knows, by family, All / None, keep / focus, Apply.
class InstrumentPicker : public View {
public:
    InstrumentPicker() { setHidden(true); }
    std::function<void(const std::vector<int>& programs, bool isFocused)> onApply;
    std::function<void()> onClose;
    std::string applyTitle = "Apply";
    bool isFocused = false;
    bool isShowing() const { return !hidden(); }
    void showWithSelection(const std::vector<int>& programs, bool focused);
    void dismiss();
    void toggleProgram(int program);
    void toggleFamilyOf(int program);
    void selectAll(bool all);
    void setFocused(bool focused);
    void apply();
    std::vector<int> selection() const;
    void draw(Gfx& g) override;
    void mouseDown(const MouseEvent& e) override;
    bool keyDown(const KeyEvent& e) override;
    bool wheel(const WheelEvent&) override { return true; }

private:
    enum class HitKind { Program, Family, All, None, Cancel, Apply, KeepMode, FocusMode };
    struct Hit {
        Rect rect;
        HitKind kind;
        int program;
    };
    void layoutPanel();
    using FamilyList = std::vector<std::pair<InstrumentFamily, std::vector<int>>>;
    std::vector<std::vector<size_t>> columnsFor(const FamilyList& families) const;
    double drawFamily(Gfx& g, const FamilyList::value_type& family, double x, double y, double w);
    void drawFooter(Gfx& g, double top);
    std::set<int> chosen_;
    std::vector<Hit> hits_;
    Rect panel_;
};

}  // namespace ttr::win
