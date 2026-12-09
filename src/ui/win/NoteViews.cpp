#include "ui/win/NoteViews.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Instruments.h"
#include "ui/win/Theme.h"

namespace ttr::win {

namespace {

constexpr double kBarStep = 3.0, kBarWidth = 2.0, kTopPad = 10.0;
constexpr uint32_t kBarColor = 0x8C96AA, kPendingBarColor = 0x4A5060, kRecordBarColor = 0xE0606C, kLaneBg = 0x181A20;
constexpr uint32_t kRollBg = 0x17191D, kBlackRow = 0x141619, kOctaveLine = 0x2A2E35, kGridLine = 0x1E2126;
constexpr double kMaxNoteSec = 30.0;  // notes that start this long before the left edge may still reach into view

// Seconds between ruler labels so that labels are at least `minPx` apart.
double rulerStep(double pxPerSec, double minPx) {
    static const double kSteps[] = {0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300};
    for (double s : kSteps)
        if (s * pxPerSec >= minPx) return s;
    return 600.0;
}

std::string rulerLabel(double sec, double step) {
    const int minutes = int(sec) / 60;
    char text[24];
    if (step < 1.0) std::snprintf(text, sizeof text, "%d:%04.1f", minutes, sec - minutes * 60.0);
    else std::snprintf(text, sizeof text, "%d:%02d", minutes, int(std::lround(sec)) % 60);
    return text;
}

// min/max of the peaks between two times (pairs per 1/kPeaksPerSecond).
bool rangeOf(const float* minMax, int count, double from, double to, float* lo, float* hi) {
    const int a = std::max(0, int(from * kPeaksPerSecond)), b = std::min(count, int(std::ceil(to * kPeaksPerSecond)));
    if (b <= a) return false;
    *lo = 0.0f;
    *hi = 0.0f;
    for (int i = a; i < b; ++i) {
        *lo = std::min(*lo, minMax[2 * i]);
        *hi = std::max(*hi, minMax[2 * i + 1]);
    }
    return true;
}

}  // namespace

// ============================================================ WaveLane

void WaveLane::update(DocumentPtr doc, const RecordingView& recording, bool isRecording, double playhead) {
    doc_ = std::move(doc);
    rec_ = recording;
    isRecording_ = isRecording;
    playhead_ = playhead;
    setNeedsDisplay();
}

void WaveLane::seekAt(Point p) {
    if (!doc_ || doc_->lengthSec <= 0.0 || !onSeek) return;
    onSeek(std::clamp(tl_->timeForX(p.x - kKeyboardWidth), 0.0, doc_->lengthSec));
}

void WaveLane::mouseDown(const MouseEvent& e) {
    if (e.at.x < kKeyboardWidth) return;
    seeking_ = true;
    seekAt(e.at);
}
void WaveLane::mouseDragged(const MouseEvent& e) {
    if (seeking_) seekAt(e.at);
}
void WaveLane::mouseUp(const MouseEvent&) { seeking_ = false; }
bool WaveLane::wheel(const WheelEvent& e) { return onWheel && onWheel(e, e.at.x - kKeyboardWidth); }

void WaveLane::drawBars(Gfx& g, const Rect& wave) {
    const float* minMax = nullptr;
    int count = 0;
    bool live = false;
    if (isRecording_ && rec_.minMax && rec_.count > 0) {
        minMax = rec_.minMax;
        count = rec_.count;
        live = true;
    } else if (doc_ && doc_->peaks && doc_->peaks->count() > 0) {
        minMax = doc_->peaks->minMax.data();
        count = doc_->peaks->count();
    }
    if (!minMax) return;
    const bool transcribing = doc_ && doc_->transcription.isActive() && !live;
    const double finalized = doc_ ? doc_->transcription.finalizedSec : 0.0;
    const double mid = wave.midY(), half = wave.h / 2.0 - 2;
    for (double x = 0; x < wave.w; x += kBarStep) {
        const double t0 = tl_->timeForX(x), t1 = tl_->timeForX(x + kBarStep);
        float lo, hi;
        if (t1 < 0.0 || !rangeOf(minMax, count, t0, t1, &lo, &hi)) continue;
        const double top = mid - std::min(1.0f, hi) * half, bottom = mid - std::max(-1.0f, lo) * half;
        const uint32_t color = live ? kRecordBarColor : (transcribing && t0 >= finalized ? kPendingBarColor : kBarColor);
        g.fillRect({kKeyboardWidth + x, top, kBarWidth, std::max(1.0, bottom - top)}, hex(color));
    }
}

void WaveLane::drawRuler(Gfx& g, const Rect& ruler) {
    g.fillRect(ruler, hex(0x14161A));
    g.fillRect({0, ruler.y, ruler.w, 1}, kBorder());
    const double step = rulerStep(tl_->pxPerSec, 90.0);
    const double first = std::floor(std::max(0.0, tl_->scrollSec) / step) * step;
    const Font font = monoFont(11, Weight::Regular);
    for (double t = first;; t += step) {
        const double x = noteX(t);
        if (x > ruler.w) break;
        if (x < kKeyboardWidth - 1) continue;
        g.fillRect({std::round(x), ruler.y + 6, 1, ruler.h - 6}, hex(0x2C3038));
        g.text(rulerLabel(t, step), {x + 6, ruler.y, 80, ruler.h}, font, hex(0x6F7684));
    }
}

void WaveLane::draw(Gfx& g) {
    const Rect b = bounds();
    g.fillRect(b, hex(kLaneBg));
    const Rect ruler{0, b.h - kRulerHeight, b.w, kRulerHeight};
    const Rect wave{kKeyboardWidth, kTopPad, b.w - kKeyboardWidth, ruler.y - kTopPad - 6};
    g.fillRect({0, 0, kKeyboardWidth, ruler.y}, hex(0x14161A));
    const Font font = monoFont(10, Weight::Regular);
    g.text("+1.0", {0, wave.y, kKeyboardWidth - 10, 14}, font, hex(0x5C6370), Align::Right);
    g.text("0", {0, wave.midY() - 7, kKeyboardWidth - 10, 14}, font, hex(0x5C6370), Align::Right);
    g.text("-1.0", {0, wave.maxY() - 14, kKeyboardWidth - 10, 14}, font, hex(0x5C6370), Align::Right);
    g.fillRect({kKeyboardWidth, std::round(wave.midY()), wave.w, 1}, hex(0x23262D));
    drawBars(g, wave);
    drawRuler(g, ruler);
    if (doc_ && !isRecording_) {  // playhead with a triangle on top
        const double x = std::round(noteX(playhead_)) + 0.5;
        if (x >= kKeyboardWidth && x <= b.w) {
            g.fillRect({x - 0.5, 0, 1.5, b.h}, hex(0xF2F4F7));
            Path tri;
            tri.moveTo(x - 6, 0);
            tri.lineTo(x + 6, 0);
            tri.lineTo(x, 9);
            tri.close();
            g.fillPath(tri, hex(0xF2F4F7));
        }
    }
}

// ============================================================ PianoRoll

void PianoRoll::update(DocumentPtr doc, const MixerState& mixer, double playhead) {
    doc_ = std::move(doc);
    mixer_ = mixer;
    playhead_ = playhead;
    setNeedsDisplay();
}

void PianoRoll::setHover(const Point* p) {
    hasHover_ = p != nullptr;
    if (p) hover_ = *p;
    setNeedsDisplay();
}

void PianoRoll::mouseMoved(const MouseEvent& e) { setHover(&e.at); }
void PianoRoll::mouseExited() { setHover(nullptr); }
bool PianoRoll::wheel(const WheelEvent& e) { return onWheel && onWheel(e, e.at.x - kKeyboardWidth); }

void PianoRoll::mouseDown(const MouseEvent& e) {
    if (!doc_ || e.at.x < kKeyboardWidth || !onSeek) return;
    onSeek(std::clamp(tl_->timeForX(e.at.x - kKeyboardWidth), 0.0, doc_->lengthSec));
}
void PianoRoll::mouseDragged(const MouseEvent& e) { mouseDown(e); }

int PianoRoll::drawNotes(Gfx& g, const Rect& b) {
    if (!doc_ || doc_->notes.empty()) return -1;
    const std::vector<NoteEvent>& notes = doc_->notes;
    const double fromSec = tl_->timeForX(0) - kMaxNoteSec, toSec = tl_->timeForX(b.w - kKeyboardWidth);
    const auto first = std::lower_bound(notes.begin(), notes.end(), fromSec, [](const NoteEvent& n, double t) { return n.startSec < t; });
    const double rowH = tl_->rowH, barH = std::max(2.0, rowH - 2.0);
    int hovered = -1;
    g.pushClip({kKeyboardWidth, 0, b.w - kKeyboardWidth, b.h});
    for (auto it = first; it != notes.end() && it->startSec <= toSec; ++it) {
        const double x0 = noteX(it->startSec), x1 = noteX(it->endSec);
        if (x1 < kKeyboardWidth) continue;
        const double y = yForPitch(it->pitch);
        if (y > b.h || y + rowH < 0) continue;
        const Rect bar{std::round(x0), std::round(y + 1), std::max(3.0, std::round(x1 - x0)), barH};
        const bool audible = mixer_.isAudible(it->program);
        g.fillRounded(bar, std::min(2.5, barH / 3), hex(instrumentRGB(it->program), audible ? 0.92 : 0.18));
        if (hasHover_ && bar.inset(-1, -1).contains(hover_)) hovered = int(it - notes.begin());
    }
    g.popClip();
    return hovered;
}

void PianoRoll::drawKeyboard(Gfx& g, const Rect& b) {
    g.fillRect({0, 0, kKeyboardWidth, b.h}, hex(0xE9EBEE));
    const double rowH = tl_->rowH;
    const Font font = uiFont(std::min(10.0, rowH - 1), Weight::Semibold);
    for (int pitch = kMaxNote; pitch >= kMinNote; --pitch) {
        const double y = yForPitch(pitch);
        if (y > b.h || y + rowH < 0) continue;
        if (isBlackKey(pitch)) g.fillRect({0, y, kKeyboardWidth * 0.62, rowH}, hex(0x1B1D21));
        else if (pitch % 12 == 4 || pitch % 12 == 11) g.fillRect({0, std::round(y), kKeyboardWidth, 1}, hex(0xB8BDC5));  // E-F and B-C
        if (pitch % 12 == 0 && rowH >= 7) g.text(noteName(pitch), {kKeyboardWidth - 34, y, 30, rowH}, font, hex(0x6A707B), Align::Right);
    }
    g.fillRect({kKeyboardWidth - 1, 0, 1, b.h}, hex(0x0E0F12));
}

void PianoRoll::drawHoverLabel(Gfx& g, int index) {
    if (index < 0 || !doc_ || size_t(index) >= doc_->notes.size()) return;
    const NoteEvent& n = doc_->notes[size_t(index)];
    std::string text = noteName(n.pitch) + " · " + instrumentName(n.program);
    if (n.program == kDrumProgram) text = "Drums · key " + std::to_string(n.pitch);
    const Font font = uiFont(11, Weight::Semibold);
    const double w = g.textWidth(text, font) + 14, h = 20;
    Rect pill{hover_.x + 12, hover_.y - h - 6, w, h};
    if (pill.maxX() > frame().w - 4) pill.x = hover_.x - 12 - w;
    if (pill.y < 2) pill.y = hover_.y + 14;
    g.fillRounded(pill, 5, hex(0x08090B, 0.9));
    g.strokeRounded(pill, 5, hex(instrumentRGB(n.program), 0.8), 1.0);
    g.text(text, pill.inset(7, 0), font, kText());
}

void PianoRoll::draw(Gfx& g) {
    const Rect b = bounds();
    g.fillRect(b, hex(kRollBg));
    const double rowH = tl_->rowH;
    for (int pitch = kMaxNote; pitch >= kMinNote; --pitch) {  // rows
        const double y = yForPitch(pitch);
        if (y > b.h || y + rowH < 0) continue;
        if (isBlackKey(pitch)) g.fillRect({kKeyboardWidth, y, b.w - kKeyboardWidth, rowH}, hex(kBlackRow));
        if (pitch % 12 == 0) g.fillRect({kKeyboardWidth, std::round(y + rowH) - 1, b.w - kKeyboardWidth, 1}, hex(kOctaveLine));  // a line under every C
    }
    {  // time grid
        static const double kSteps[] = {0.25, 0.5, 1, 2, 5, 10, 15, 30, 60};
        double step = 120.0;
        for (double s : kSteps)
            if (s * tl_->pxPerSec >= 90.0) { step = s; break; }
        for (double t = std::floor(std::max(0.0, tl_->scrollSec) / step) * step;; t += step) {
            const double x = noteX(t);
            if (x > b.w) break;
            if (x >= kKeyboardWidth) g.fillRect({std::round(x), 0, 1, b.h}, hex(kGridLine));
        }
    }
    hovered_ = drawNotes(g, b);
    if (doc_ && doc_->transcription.isActive()) {  // the part the model has not reached yet
        const double x = std::max(kKeyboardWidth, noteX(doc_->transcription.finalizedSec));
        const double end = doc_->lengthSec > 0.0 ? std::min(b.w, noteX(doc_->lengthSec)) : b.w;
        if (x < end) {
            g.fillRect({x, 0, end - x, b.h}, hex(0x000000, 0.35));
            g.fillRect({x, 0, 2, b.h}, hex(0x5B8CFF, 0.7));
            std::string label = doc_->transcription.phase == TranscriptionPhase::Loading ? "Loading…" : "Transcribing…";
            if (!doc_->transcription.message.empty()) label = doc_->transcription.message;
            g.text(label, {x + 12, 10, std::max(0.0, end - x - 20), 18}, uiFont(12, Weight::Semibold), hex(0x9DB8FF));
        }
    }
    if (doc_) {
        const double x = std::round(noteX(playhead_)) + 0.5;
        if (x >= kKeyboardWidth && x <= b.w) g.fillRect({x - 0.5, 0, 1.5, b.h}, hex(0xF2F4F7));
    }
    drawKeyboard(g, b);
    drawHoverLabel(g, hovered_);
}

}  // namespace ttr::win
