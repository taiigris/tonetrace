#include "ui/win/Panels.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Instruments.h"
#include "core/Logger.h"
#include "core/Platform.h"
#include "core/Version.h"
#include "ui/win/Logo.h"
#include "ui/win/Theme.h"

namespace ttr::win {

// ============================================================ strips

void StripToggle::draw(Gfx& g) {
    g.fillRounded(bounds(), 4, isOn ? hex(onColor, 0.85) : kPanelRaised());
    g.text(letter, bounds(), monoFont(11, Weight::Bold), isOn ? hex(0x111214) : kDim(), Align::Center);
}

namespace {
constexpr double kStripPad = 20, kChipW = 38, kChipH = 26, kToggleW = 28, kToggleH = 24;
}

InstrumentStrip::InstrumentStrip(int program)
    : program_(program), name_(instrumentName(program)), chip_(instrumentAbbreviation(program)), color_(instrumentRGB(program)) {
    mute_ = add<StripToggle>();
    mute_->letter = "M";
    mute_->onColor = 0xE08A2E;
    mute_->toolTip = "Mute " + name_ + " (playback and export)";
    mute_->onClick = [this] { mix_.mute = !mix_.mute; mute_->setOn(mix_.mute); emit(); };
    solo_ = add<StripToggle>();
    solo_->letter = "S";
    solo_->onColor = 0xE5C14D;
    solo_->toolTip = "Solo " + name_ + " (playback and export)";
    solo_->onClick = [this] { mix_.solo = !mix_.solo; solo_->setOn(mix_.solo); emit(); };
    fader_ = add<LineSlider>();
    fader_->trackColor = color_;
    fader_->defaultValue = kUnityFader;
    fader_->value = mix_.gain;
    fader_->valueText = [](double v) { return dbText(faderToDb(float(v))); };
    fader_->toolTip = "Volume of the notes in the playback (double-click: 0 dB)";
    fader_->onChange = [this](double v) { mix_.gain = float(v); emit(); };
    meter_ = add<Meter>();
    setFrame({0, 0, 300, kStripHeight});
}

void InstrumentStrip::layout() {
    const double w = frame().w;
    solo_->setFrame({w - kStripPad - kToggleW, 18, kToggleW, kToggleH});
    mute_->setFrame({w - kStripPad - 2 * kToggleW - 6, 18, kToggleW, kToggleH});
    const double textX = kStripPad + kChipW + 14;
    fader_->setFrame({textX - 6, 62, w - textX - kStripPad + 6, 20});
    meter_->setFrame({textX, 90, w - textX - kStripPad - 44, 4});
}

void InstrumentStrip::setInfo(const std::string& text) {
    if (text != info) { info = text; setNeedsDisplay(); }
}
void InstrumentStrip::setAudible(bool audible) {
    if (audible != isAudible) { isAudible = audible; setNeedsDisplay(); }
}
void InstrumentStrip::setMix(const InstrumentMix& mix) {
    mix_ = mix;
    mute_->setOn(mix.mute);
    solo_->setOn(mix.solo);
    if (!fader_->isDragging()) fader_->setValue(mix.gain);
}

void InstrumentStrip::draw(Gfx& g) {
    const Rect b = bounds();
    drawChip(g, {kStripPad, 18, kChipW, kChipH}, chip_, color_, !isAudible);
    const double textX = kStripPad + kChipW + 14;
    g.text(name_, {textX, 12, b.w - textX - 90, 22}, uiFont(16, Weight::Semibold), isAudible ? kText() : kDim());
    g.text(info, {textX, 34, b.w - textX - 20, 16}, monoFont(11, Weight::Regular), kDim(), Align::Left, 0.3);
    g.fillRect({0, b.h - 1, b.w, 1}, kBorder());
}

// ============================================================ banner

namespace {
constexpr double kBannerSeconds = 9.0, kCloseWidth = 26;
}

void Banner::show(const std::string& text, NoticeLevel level) {
    text_ = text;
    level_ = level;
    hideAt_ = level == NoticeLevel::Error ? 0.0 : nowSeconds() + kBannerSeconds;
    setHidden(false);
    setNeedsDisplay();
}

void Banner::tick() {
    if (!hidden() && hideAt_ > 0.0 && nowSeconds() >= hideAt_) setHidden(true);
}

void Banner::mouseDown(const MouseEvent& e) {
    if (e.at.x > frame().w - kCloseWidth - 6) hide();
}

void Banner::draw(Gfx& g) {
    const Rect b = bounds();
    const uint32_t colors[] = {0x1F6F78, 0x8A5A12, 0x8E2433};
    g.fillRounded(b, 6, hex(colors[int(level_)], 0.96));
    static const char* const marks[] = {"i", "!", "!"};
    g.text(marks[int(level_)], {8, 0, 16, b.h}, uiFont(13, Weight::Heavy), kText(), Align::Center);
    const Rect box{30, 0, b.w - 30 - kCloseWidth - 8, b.h};
    const Font f = uiFont(12, Weight::Medium);
    const double textH = std::min(b.h - 8, g.wrappedHeight(text_, box.w, f));  // two lines at most
    g.textWrapped(text_, {box.x, std::round((b.h - textH) / 2), box.w, textH}, f, kText());
    g.text("×", {b.w - kCloseWidth - 6, 0, kCloseWidth, b.h}, uiFont(16, Weight::Medium), kText(), Align::Center);
}

// ============================================================ diagnostics

namespace {
constexpr double kDiagMaxWidth = 560, kDiagMaxHeight = 360, kDiagPad = 14, kDiagButtonH = 24, kDiagLineH = 17;
}

DiagnosticsPanel::DiagnosticsPanel() {
    setHidden(true);
    auto addButton = [this](const char* title, const char* tip, std::function<void()> action) {
        TextButton* b = add<TextButton>(title);
        b->toolTip = tip;
        b->onClick = std::move(action);
        buttons_.push_back(b);
    };
    addButton("Copy report", "Copy the diagnostics text to the clipboard", [this] { copyReport(); });
    addButton("Save report…", "Save the diagnostics text as a file", [this] { saveReport(); });
    addButton("Open log folder", "Show the log folder in Explorer", [this] { openLogFolder(); });
    addButton("Close", "Close this panel", [this] { if (onClose) onClose(); });
}

Rect DiagnosticsPanel::panelRect() const {
    const double w = std::min(kDiagMaxWidth, frame().w - 20), h = std::min(kDiagMaxHeight, frame().h - 20);
    return {std::floor((frame().w - w) / 2), std::floor((frame().h - h) / 2), w, h};
}

void DiagnosticsPanel::layout() {
    const Rect p = panelRect();
    const double gap = 6, widths[] = {96, 98, 112, 64};
    double x = p.x + kDiagPad;
    const double y = p.maxY() - kDiagPad - kDiagButtonH;
    for (size_t i = 0; i < buttons_.size(); ++i) {
        buttons_[i]->setFrame({x, y, widths[i], kDiagButtonH});
        x += widths[i] + gap;
    }
}

void DiagnosticsPanel::setHidden(bool hidden) {
    View::setHidden(hidden);
    if (!hidden) layout();
}

void DiagnosticsPanel::update(const DiagnosticsSnapshot& snapshot) {
    snap_ = snapshot;
    if (!hidden()) setNeedsDisplay();
}

std::string DiagnosticsPanel::reportText() const { return formatReport(snap_); }

void DiagnosticsPanel::copyReport() {
    Host* h = host();
    const bool ok = h && h->copyText(reportText());
    if (onMessage) onMessage(ok ? "Diagnostics report copied to the clipboard" : "Could not copy the report");
}

void DiagnosticsPanel::saveReport() {
    Host* h = host();
    if (!h) return;
    const std::string path = h->saveFileDialog("Save the diagnostics report", "Tonetrace report.txt", "txt");
    if (path.empty()) return;
    const std::string text = reportText();
    std::FILE* f = openFile(path, "wb");
    const bool ok = f && std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (f) std::fclose(f);
    if (onMessage) onMessage(ok ? "Report saved to " + path.substr(lastSeparator(path) + 1) : "Could not save the report to " + path);
}

void DiagnosticsPanel::openLogFolder() {
    const std::string dir = Logger::instance().directory();
    makeDirectories(dir);
    Host* h = host();
    if ((!h || !h->openFolder(dir)) && onMessage) onMessage("Could not open the log folder");
}

void DiagnosticsPanel::draw(Gfx& g) {
    g.fillRect(bounds(), hex(0x000000, 0.55));
    const Rect p = panelRect();
    g.fillRounded(p, 10, kPanel());
    g.strokeRounded(p, 10, kBorder(), 1.0);
    constexpr double kHeaderMark = 20;
    drawMark(g, {p.x + kDiagPad, p.y + 10, kHeaderMark, kHeaderMark});
    g.text("DIAGNOSTICS", {p.x + kDiagPad + kHeaderMark + 8, p.y + 10, 200, kHeaderMark}, uiFont(11, Weight::Heavy), kAccent(), Align::Left, 1.8);

    const DiagnosticsSnapshot& d = snap_;
    char line[512];
    std::vector<std::pair<std::string, std::string>> rows;
    std::snprintf(line, sizeof line, "%s (build %s)  ·  instance #%d", TTR_VERSION_STRING, TTR_BUILD_HASH, d.instanceId);
    rows.push_back({"Version", line});
    rows.push_back({"Host", d.host.empty() ? "unknown" : d.host});
    std::snprintf(line, sizeof line, "%.0f Hz  ·  block %d (max %d)  ·  %d ch  ·  %s", d.sampleRate, d.lastBlock, d.maxBlock, d.channels,
                  d.isOffline ? "offline" : "realtime");
    rows.push_back({"Audio", line});
    std::snprintf(line, sizeof line, "avg %.2f %%  ·  peak %.2f %%  ·  overruns %llu of %llu blocks", d.dspAvgPercent, d.dspPeakPercent,
                  static_cast<unsigned long long>(d.overruns), static_cast<unsigned long long>(d.blocks));
    rows.push_back({"DSP load", line});
    std::snprintf(line, sizeof line, "%.0f ms behind the live audio", d.workerDelayMs);
    rows.push_back({"Worker lag", line});
    std::snprintf(line, sizeof line, "%.1f s  ·  capture memory %.1f MB", d.recordedSeconds, d.captureMegabytes);
    rows.push_back({"Recording", line});
    std::snprintf(line, sizeof line, "%.0f fps  ·  frame %.2f ms", d.uiFps, d.uiFrameMs);
    rows.push_back({"Editor", line});
    rows.push_back({"Last MIDI file", d.lastMidiPath.empty() ? "-" : d.lastMidiPath});
    rows.push_back({"Last error", d.lastError.empty() ? "-" : d.lastError});
    double y = p.y + 40;
    const double labelW = 96, valueX = p.x + kDiagPad + labelW;
    for (const auto& row : rows) {
        g.text(row.first, {p.x + kDiagPad, y, labelW, kDiagLineH}, uiFont(11, Weight::Medium), kDim());
        g.text(row.second, {valueX, y, p.maxX() - valueX - kDiagPad, kDiagLineH}, monoFont(11, Weight::Regular), kText(), Align::Left, 0.0, Trim::Middle);
        y += kDiagLineH + 4;
    }
}

// ============================================================ About

namespace {
constexpr double kFadeSeconds = 0.15;
constexpr double kCardW = 360, kCardH = 340, kMarkSide = 92, kLetteringW = 214, kCloseSide = 24, kLinkH = 22;
}

AboutPanel::AboutPanel() {
    setHidden(true);
    close_ = add<TextButton>("✕");
    close_->toolTip = "Close";
    close_->onClick = [this] { dismiss(); };
    diagnostics_ = add<Link>("Diagnostics");
    diagnostics_->toolTip = "Open the diagnostics panel";
    diagnostics_->onClick = [this] {
        dismiss();
        if (onOpenDiagnostics) onOpenDiagnostics();
    };
    log_ = add<Link>("Open log folder");
    log_->toolTip = "Show the log folder in Explorer";
    log_->onClick = [this] {
        if (onOpenLogFolder) onOpenLogFolder();
    };
}

Rect AboutPanel::cardRect() const {
    const double w = std::min(kCardW, frame().w - 20), h = std::min(kCardH, frame().h - 20);
    return {std::floor((frame().w - w) / 2), std::floor((frame().h - h) / 2), w, h};
}

void AboutPanel::layout() {
    const Rect c = cardRect();
    close_->setFrame({c.maxX() - 12 - kCloseSide, c.y + 12, kCloseSide, kCloseSide});
    const double linksY = c.maxY() - 24 - kLinkH, w1 = 90, w2 = 112, gap = 20, x = std::floor(c.midX() - (w1 + gap + w2) / 2);
    diagnostics_->setFrame({x, linksY, w1, kLinkH});
    log_->setFrame({x + w1 + gap, linksY, w2, kLinkH});
}

void AboutPanel::show() {
    if (showing_) return;
    showing_ = true;
    layout();
    setHidden(false);
    fadeFrom_ = opacity;
    fadeTo_ = 1.0;
    fadeStart_ = nowSeconds();
    if (Host* h = host()) h->setKeyView(this);
    tick();
}

void AboutPanel::dismiss() {
    if (!showing_) return;
    showing_ = false;
    fadeFrom_ = opacity;
    fadeTo_ = 0.0;
    fadeStart_ = nowSeconds();
    if (Host* h = host())
        if (h->keyView() == this) h->setKeyView(nullptr);
    tick();
}

void AboutPanel::tick() {
    if (hidden()) return;
    const double t = std::clamp((nowSeconds() - fadeStart_) / kFadeSeconds, 0.0, 1.0);
    const double eased = t * t * (3.0 - 2.0 * t);  // ease in-out
    opacity = fadeFrom_ + (fadeTo_ - fadeFrom_) * eased;
    if (t >= 1.0 && !showing_) {
        opacity = 0.0;
        setHidden(true);
    }
    setNeedsDisplay();
}

void AboutPanel::mouseDown(const MouseEvent& e) {
    if (!cardRect().contains(e.at)) dismiss();
}

bool AboutPanel::keyDown(const KeyEvent& e) {
    if (e.key == Key::Escape) dismiss();
    return true;  // everything else is swallowed: the editor behind the backdrop is not usable
}

void AboutPanel::draw(Gfx& g) {
    g.fillRect(bounds(), hex(0x000000, 0.62));
    const Rect c = cardRect();
    g.fillRounded(c, 14, kPanel());
    g.strokeRounded(c, 14, kBorder(), 1.0);
    double y = c.y + 34;
    drawMark(g, {std::floor(c.midX() - kMarkSide / 2), y, kMarkSide, kMarkSide});
    y += kMarkSide + 20;
    drawLettering(g, {std::floor(c.midX() - kLetteringW / 2), y, kLetteringW, kLetteringW / kLetteringAspect}, kText());
    y += kLetteringW / kLetteringAspect + 22;
    char version[96];
    std::snprintf(version, sizeof version, "Version %s (Build %s)", TTR_VERSION_STRING, TTR_BUILD_HASH);
    g.text(version, {c.x, y, c.w, 18}, uiFont(13, Weight::Semibold), kText(), Align::Center);
    y += 24;
    g.text("Trace the notes in any sample", {c.x, y, c.w, 18}, uiFont(12), kDim(), Align::Center);
    y += 24;
    g.text("© 2026 Tonetrace", {c.x, y, c.w, 18}, uiFont(11), hex(0x5E6675), Align::Center);
}

// ============================================================ instrument picker

namespace {
constexpr double kMaxPanelWidth = 920, kMargin = 24, kPad = 24, kHeaderH = 150, kFooterH = 68, kFamilyH = 30, kRowH = 26, kColumnGap = 20;
constexpr double kModeH = 30, kBox = 14, kPickChipW = 36, kPickChipH = 18, kButtonH = 34, kNarrowPanel = 760;
constexpr uint32_t kBoxOff = 0x4A4F57;

double blockHeight(const std::vector<int>& members) { return kFamilyH + double(members.size()) * kRowH + 8; }

std::vector<std::pair<InstrumentFamily, std::vector<int>>> families() {
    std::vector<std::pair<InstrumentFamily, std::vector<int>>> out;
    for (int p : selectableInstruments()) {
        const InstrumentFamily f = instrumentFamily(p);
        if (out.empty() || out.back().first != f) out.push_back({f, {}});
        out.back().second.push_back(p);
    }
    return out;
}

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

void drawBox(Gfx& g, const Rect& r, int state) {  // 0 off, 1 some, 2 on
    if (state == 0) {
        g.strokeRounded(r, 3, hex(kBoxOff), 1.2);
        return;
    }
    g.fillRounded(r, 3, kAccent());
    Path p;
    if (state == 1) {
        p.moveTo(r.x + 3.5, r.midY());
        p.lineTo(r.maxX() - 3.5, r.midY());
    } else {
        p.moveTo(r.x + 3, r.midY());
        p.lineTo(r.x + 6, r.maxY() - 3.5);
        p.lineTo(r.maxX() - 3, r.y + 3.5);
    }
    g.strokePath(p, kOnAccent(), 1.8);
}

void drawRadio(Gfx& g, const Rect& r, bool isOn) {
    g.strokeEllipse(r.inset(0.6, 0.6), isOn ? kAccent() : hex(kBoxOff), 1.2);
    if (isOn) g.fillEllipse(r.inset(3.5, 3.5), kAccent());
}

}  // namespace

void InstrumentPicker::showWithSelection(const std::vector<int>& programs, bool focused) {
    isFocused = focused;
    const std::vector<int> normal = normalizedSelection(programs);
    const std::vector<int>& all = selectableInstruments();
    chosen_ = normal.empty() ? std::set<int>(all.begin(), all.end()) : std::set<int>(normal.begin(), normal.end());
    setHidden(false);
    if (Host* h = host()) h->setKeyView(this);
    setNeedsDisplay();
}

void InstrumentPicker::dismiss() {
    if (hidden()) return;
    setHidden(true);
    if (Host* h = host())
        if (h->keyView() == this) h->setKeyView(nullptr);
    if (onClose) onClose();
}

std::vector<int> InstrumentPicker::selection() const { return normalizedSelection(std::vector<int>(chosen_.begin(), chosen_.end())); }

void InstrumentPicker::toggleProgram(int program) {
    if (chosen_.count(program)) chosen_.erase(program);
    else chosen_.insert(program);
    setNeedsDisplay();
}

void InstrumentPicker::toggleFamilyOf(int program) {
    const InstrumentFamily family = instrumentFamily(program);
    std::vector<int> members;
    for (int p : selectableInstruments())
        if (instrumentFamily(p) == family) members.push_back(p);
    const bool isFull = std::all_of(members.begin(), members.end(), [&](int p) { return chosen_.count(p) > 0; });
    for (int p : members) {
        if (isFull) chosen_.erase(p);
        else chosen_.insert(p);
    }
    setNeedsDisplay();
}

void InstrumentPicker::selectAll(bool all) {
    const std::vector<int>& programs = selectableInstruments();
    chosen_ = all ? std::set<int>(programs.begin(), programs.end()) : std::set<int>();
    setNeedsDisplay();
}

void InstrumentPicker::setFocused(bool focused) {
    isFocused = focused;
    setNeedsDisplay();
}

void InstrumentPicker::apply() {
    if (chosen_.empty()) return;  // the model needs at least one instrument
    const std::vector<int> programs = selection();
    if (onApply) onApply(programs, isFocused);
    dismiss();
}

// Families flow top to bottom into the columns; a column ends once it holds its share of the total height.
std::vector<std::vector<size_t>> InstrumentPicker::columnsFor(const FamilyList& all) const {
    const int count = panel_.w < kNarrowPanel ? 3 : 4;
    double total = 0;
    for (const auto& f : all) total += blockHeight(f.second);
    const double share = total / count;
    std::vector<std::vector<size_t>> columns(1);
    double filled = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        const double h = blockHeight(all[i].second);
        if (!columns.back().empty() && filled + h / 2 > share && int(columns.size()) < count) {
            columns.emplace_back();
            filled = 0;
        }
        columns.back().push_back(i);
        filled += h;
    }
    return columns;
}

void InstrumentPicker::layoutPanel() {
    const Rect b = bounds();
    const double width = std::min(kMaxPanelWidth, b.w - 2 * kMargin);
    panel_ = {0, 0, width, 0};  // the width decides the column count
    const FamilyList all = families();
    double body = 0;
    for (const auto& column : columnsFor(all)) {
        double h = 0;
        for (size_t i : column) h += blockHeight(all[i].second);
        body = std::max(body, h);
    }
    const double height = std::min(b.h - 2 * kMargin, kHeaderH + body + kFooterH);
    panel_ = {std::floor((b.w - width) / 2), std::max(kMargin, std::floor((b.h - height) / 2)), width, height};
}

double InstrumentPicker::drawFamily(Gfx& g, const FamilyList::value_type& family, double x, double y, double w) {
    const auto& members = family.second;
    const size_t on = size_t(std::count_if(members.begin(), members.end(), [&](int p) { return chosen_.count(p) > 0; }));
    drawBox(g, {x, y + (kFamilyH - kBox) / 2, kBox, kBox}, on == 0 ? 0 : on == members.size() ? 2 : 1);
    g.text(upper(instrumentFamilyName(family.first)), {x + kBox + 10, y, w - kBox - 10, kFamilyH}, uiFont(11, Weight::Bold), kDim(), Align::Left, 1.5);
    hits_.push_back({{x, y, w, kFamilyH}, HitKind::Family, members.front()});
    y += kFamilyH;
    for (int p : members) {
        const bool isOn = chosen_.count(p) > 0;
        drawBox(g, {x, y + (kRowH - kBox) / 2, kBox, kBox}, isOn ? 2 : 0);
        drawChip(g, {x + kBox + 10, y + (kRowH - kPickChipH) / 2, kPickChipW, kPickChipH}, instrumentAbbreviation(p), instrumentRGB(p), !isOn);
        g.text(instrumentName(p), {x + kBox + kPickChipW + 20, y, w - kBox - kPickChipW - 20, kRowH}, uiFont(13), isOn ? kText() : kDim());
        hits_.push_back({{x, y, w, kRowH}, HitKind::Program, p});
        y += kRowH;
    }
    return y + 8;
}

void InstrumentPicker::drawFooter(Gfx& g, double top) {
    const Rect p = panel_;
    g.fillRect({p.x, top, p.w, 1}, kBorder());
    const double y = top + (kFooterH - kButtonH) / 2;
    auto button = [&](const Rect& r, const std::string& title, bool accent, bool enabled, HitKind kind) {
        g.fillRounded(r, kRadius, accent && enabled ? kAccent() : kPanelRaised());
        if (!accent) g.strokeRounded(r, kRadius, kBorder());
        const Color c = !enabled ? hex(0x5A5F67) : accent ? kOnAccent() : kText();
        g.text(title, r, uiFont(13, Weight::Semibold), c, Align::Center);
        if (enabled) hits_.push_back({r, kind, 0});
    };
    double x = p.x + kPad;
    button({x, y, 64, kButtonH}, "All", false, true, HitKind::All);
    x += 64 + 8;
    button({x, y, 72, kButtonH}, "None", false, true, HitKind::None);
    x += 72 + 16;
    double right = p.maxX() - kPad;
    const double applyW = std::max(120.0, g.textWidth(applyTitle, uiFont(13, Weight::Semibold)) + 36);
    button({right - applyW, y, applyW, kButtonH}, applyTitle, true, !chosen_.empty(), HitKind::Apply);
    right -= applyW + 8;
    button({right - 90, y, 90, kButtonH}, "Cancel", false, true, HitKind::Cancel);
    right -= 90 + 16;
    const size_t total = selectableInstruments().size();
    std::string summary = std::to_string(chosen_.size()) + " of " + std::to_string(total) + " instruments";
    if (chosen_.empty()) summary = "Choose at least one instrument";
    else if (chosen_.size() == total) summary = "All " + std::to_string(total) + " instruments";
    else if (chosen_.size() <= 2) summary = selectionSummary(selection());
    g.text(summary, {x, top, std::max(0.0, right - x), kFooterH}, uiFont(12, Weight::Semibold), chosen_.empty() ? hex(0xFFB35C) : kDim());
}

void InstrumentPicker::draw(Gfx& g) {
    hits_.clear();
    g.fillRect(bounds(), hex(0x0B0C0E, 0.78));
    layoutPanel();
    const Rect p = panel_;
    g.fillRounded(p, 10, kPanel());
    g.strokeRounded(p, 10, kBorder());
    g.text("Instruments", {p.x + kPad, p.y + 16, p.w - 2 * kPad, 26}, uiFont(18, Weight::Semibold), kText());
    g.text("Only the notes of the chosen instruments are shown, played and exported.", {p.x + kPad, p.y + 44, p.w - 2 * kPad, 20}, uiFont(12), kDim());
    auto mode = [&](const std::string& title, const std::string& detail, double y, bool isOn, HitKind kind) {
        const Rect row{p.x + kPad, y, p.w - 2 * kPad, kModeH};
        drawRadio(g, {row.x, y + (kModeH - kBox) / 2, kBox, kBox}, isOn);
        const Font font = uiFont(13, Weight::Semibold);
        const double titleW = g.textWidth(title, font);
        g.text(title, {row.x + kBox + 10, y, titleW + 4, kModeH}, font, isOn ? kText() : kDim());
        const double detailX = row.x + kBox + 10 + titleW + 12;
        g.text(detail, {detailX, y, std::max(0.0, row.maxX() - detailX), kModeH}, uiFont(12), kDim());
        hits_.push_back({row, kind, 0});
    };
    mode("Keep only these", "the model hears everything, the rest is hidden - exact instruments, changes apply at once", p.y + 72, !isFocused, HitKind::KeepMode);
    mode("Model listens only for these", "digs out quiet parts, but notes of other instruments can end up on them - analyses again", p.y + 72 + kModeH,
         isFocused, HitKind::FocusMode);
    g.fillRect({p.x + kPad, p.y + kHeaderH - 12, p.w - 2 * kPad, 1}, kBorder());
    const FamilyList all = families();
    const auto columns = columnsFor(all);
    const double columnW = (p.w - 2 * kPad - kColumnGap * double(columns.size() - 1)) / double(columns.size());
    const double top = p.y + kHeaderH, bottom = p.maxY() - kFooterH;
    g.pushClip({p.x, top, p.w, std::max(0.0, bottom - top)});
    for (size_t c = 0; c < columns.size(); ++c) {
        const double x = p.x + kPad + double(c) * (columnW + kColumnGap);
        double y = top;
        for (size_t i : columns[c]) y = drawFamily(g, all[i], x, y, columnW);
    }
    g.popClip();
    hits_.erase(std::remove_if(hits_.begin(), hits_.end(), [&](const Hit& h) { return h.rect.maxY() > bottom; }), hits_.end());  // clipped rows
    drawFooter(g, bottom);
}

void InstrumentPicker::mouseDown(const MouseEvent& e) {
    if (hits_.empty()) {  // not drawn yet (tests): lay out the hit areas once
        layoutPanel();
    }
    if (!panel_.contains(e.at)) { dismiss(); return; }  // a click beside the panel cancels
    for (const Hit& h : hits_) {
        if (!h.rect.contains(e.at)) continue;
        switch (h.kind) {
            case HitKind::Program: toggleProgram(h.program); break;
            case HitKind::Family: toggleFamilyOf(h.program); break;
            case HitKind::All: selectAll(true); break;
            case HitKind::None: selectAll(false); break;
            case HitKind::Cancel: dismiss(); break;
            case HitKind::Apply: apply(); break;
            case HitKind::KeepMode: setFocused(false); break;
            case HitKind::FocusMode: setFocused(true); break;
        }
        return;
    }
}

bool InstrumentPicker::keyDown(const KeyEvent& e) {
    if (e.key == Key::Escape) { dismiss(); return true; }
    if (e.key == Key::Return) { apply(); return true; }
    return true;  // the editor behind the panel does not get keys
}

}  // namespace ttr::win
