// The main view of the Windows editor. Construction and layout follow TTRMainViewLayout.mm, the actions
// TTRMainViewActions.mm and TTRMainViewChoices.mm, timer/notices/settings TTRMainViewSystem.mm, refresh and drawing
// TTRMainView.mm. Sizes are DIPs (1280 x 800 by default, 1024 x 640 at the minimum).
#include "ui/win/MainView.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <set>

#include "analysis/ml/MuScriptorEngine.h"
#include "core/Instruments.h"
#include "core/Logger.h"
#include "core/Platform.h"
#include "core/SongImport.h"
#include "midi/ExportPlanner.h"
#include "ui/win/Theme.h"

namespace ttr::win {

namespace {

constexpr double kActiveHz = 30.0, kIdleHz = 5.0;
constexpr double kMessageSeconds = 4.0;
constexpr double kFollowEdge = 0.85, kFollowJump = 0.1;  // the view jumps when the playhead passes 85 % of it
constexpr double kPad = 24, kGap = 8, kButton = 40, kStripTop = 53, kInstrumentPillW = 136;
constexpr double kFullTimeWidth = 206, kShortTimeWidth = 118;  // "00:15.38 / 00:32.00" or "00:15.38"
constexpr double kShortPill = 84;                                // room for "MEDIUM ▾"
constexpr double kFullModelPill = 118;                           // narrower: "MEDIUM" instead of "MODEL: MEDIUM"
constexpr double kWheelPixelsPerLine = 10.0, kWheelZoomStep = 0.04, kRowZoomStep = 0.015;

std::string clockText(double sec) {
    const double s = std::max(0.0, sec);
    const int minutes = int(s) / 60;
    char text[32];
    std::snprintf(text, sizeof text, "%02d:%05.2f", minutes, s - minutes * 60.0);
    return text;
}

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string format(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char* fmt, ...) {
    char text[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof text, fmt, args);
    va_end(args);
    return text;
}

}  // namespace

// ============================================================ construction

MainView::MainView(std::shared_ptr<TTRHostBridge> b) : bridge(std::move(b)), kernel(bridge->kernel()), tl(std::make_shared<TTRTimeline>()) {
    buildTopBar();
    buildSidebar();
    buildMainArea();
    banner = add<Banner>();
    diag = add<DiagnosticsPanel>();
    diag->onClose = [this] { toggleDiagnostics(); };
    diag->onMessage = [this](const std::string& m) { showMessage(m); };
    picker = add<InstrumentPicker>();
    picker->onApply = [this](const std::vector<int>& programs, bool isFocused) { applyInstrumentSelection(programs, isFocused); };
    picker->onClose = [this] { refreshNow(); };
    about = add<AboutPanel>();
    about->onOpenDiagnostics = [this] { toggleDiagnostics(); };
    about->onOpenLogFolder = [this] { diag->openLogFolder(); };
    restoreUiSettings();
    setFrame({0, 0, kDefaultWidth, kDefaultHeight});
    refreshNow();
}

MainView::~MainView() { shutdown(); }

void MainView::attached() {
    Host* h = host();
    if (!h) return;
    isShutDown_ = false;
    h->acceptsDropFile = [](const std::string& path) { return isSongFile(path); };
    h->onDropFile = [this](const std::string& path) {
        isDropTarget_ = false;
        importSong(path);
        return true;
    };
    h->onDragHover = [this](bool isOver, bool isAcceptable) {
        isDropTarget_ = isOver && isAcceptable;
        setNeedsDisplay();
    };
    layout();
    refreshNow();
}

void MainView::shutdown() {
    isShutDown_ = true;
    if (Host* h = host()) {
        h->setTimer(0, nullptr);
        h->onDropFile = nullptr;
        h->onDragHover = nullptr;
    }
    tickHz_ = 0.0;
}

GlyphButton* addGlyph(View* parent, Glyph glyph, const std::string& title, const std::string& tip, std::function<void()> action) {
    GlyphButton* b = parent->add<GlyphButton>(glyph, title);
    b->toolTip = tip;
    b->onClick = std::move(action);
    return b;
}

void MainView::buildTopBar() {
    logo = add<LogoView>();
    logo->toolTip = "About Tonetrace";
    logo->onClick = [this] { showAbout(); };
    rewindButton = addGlyph(this, Glyph::Rewind, "", "Back to the start (Return)", [this] { rewind(); });
    playButton = addGlyph(this, Glyph::Play, "", "Play / pause the song and the notes (Space) - works while the transcription is still running",
                          [this] { togglePlay(); });
    followButton = addGlyph(this, Glyph::Follow, "", "Follow the playhead", [this] {
        tl->follow = !tl->follow;
        refreshNow();
    });
    recordButton = addGlyph(this, Glyph::Record, "", "Record the audio playing through this track; stop to transcribe it", [this] { toggleRecord(); });
    modelPill = add<Pill>();
    modelPill->toolTip = "Transcription model (MuScriptor, runs on this PC): Small (209 MB, fastest), Medium (618 MB, recommended) or Large (2.7 GB, most "
                         "accurate). Each size downloads once; weights CC BY-NC 4.0";
    modelPill->onClick = [this] { showModelMenu(); };
    auto paramSlider = [this](int paramId) {
        LineSlider* s = add<LineSlider>();
        s->defaultValue = paramSpec(paramId).defaultValue;
        auto br = bridge;
        s->onBeginEdit = [br, paramId] { br->beginEdit(paramId); };
        s->onChange = [br, paramId](double v) { br->setParameter(paramId, float(v)); };
        s->onEndEdit = [br, paramId] { br->endEdit(paramId); };
        return s;
    };
    mixSlider = paramSlider(kParamMix);
    mixSlider->leftLabel = "ORIG";
    mixSlider->rightLabel = "MIDI";
    mixSlider->toolTip = "Playback balance: the original song (left) and the transcribed notes (right)";
    volumeSlider = paramSlider(kParamVolume);
    volumeSlider->valueText = [](double v) { return dbText(faderToDb(float(v))); };
    volumeSlider->toolTip = "Playback volume (double-click: 0 dB)";
    volumeSlider->leftLabel = "VOL";
    muteButton = addGlyph(this, Glyph::Speaker, "MUTE", "Silence the track's own audio in the output (hear only Tonetrace's playback)", [this] {
        setParam(kParamMuteInput, kernel->param(kParamMuteInput) >= 0.5f ? 0.0f : 1.0f);
        refreshNow();
    });
    muteButton->isWarning = true;
    optionsButton = addGlyph(this, Glyph::Options, "", "Diagnostics: version, host, load, model status, log folder", [this] { toggleDiagnostics(); });
}

void MainView::buildSidebar() {
    instrumentPill = add<Pill>();
    instrumentPill->toolTip = "Choose the instruments to keep (all, or e.g. only drums and bass) and whether the model listens only for them";
    instrumentPill->onClick = [this] { showInstrumentPicker(); };
    strips = add<StripList>();
    masterMeter = add<Meter>();
    masterMeter->toolTip = "Output level of the plug-in";
}

void MainView::buildMainArea() {
    tempoStepper = add<Stepper>();
    tempoStepper->title = "EXPORT TEMPO";
    tempoStepper->toolTip = "Tempo of the exported MIDI file (the song's tempo is not detected): drag, scroll or click the arrows";
    auto k = kernel;
    tempoStepper->onChange = [k](double v) { k->setExportBpm(v); };
    exportButton = addGlyph(this, Glyph::Folder, "Export MIDI out", "Save the MIDI file (one track per audible instrument) (Ctrl+E)",
                            [this] { exportMidiWithPanel(); });
    dragButton = add<DragButton>(Glyph::Download, "Drag MIDI out");
    dragButton->isAccent = true;
    dragButton->toolTip = "Drag the MIDI file into your DAW: one track per audible instrument, drums on channel 10";
    dragButton->dragFileProvider = [this] { return writeMidiToMusicFolder(); };
    clearButton = addGlyph(this, Glyph::Trash, "", "Remove the song and its notes", [this] { clearSong(); });
    openButton = addGlyph(this, Glyph::Folder, "Open song…", "Choose an audio file (Ctrl+O)", [this] { openSongPanel(); });

    wave = add<WaveLane>(tl);
    wave->onSeek = [this](double sec) { seekTo(sec); };
    wave->onWheel = [this](const WheelEvent& e, double x) { return handleWheel(e, x); };
    roll = add<PianoRoll>(tl);
    roll->onSeek = [this](double sec) { seekTo(sec); };
    roll->onWheel = [this](const WheelEvent& e, double x) { return handleWheel(e, x); };
    scroll = add<ScrollBar>();
    scroll->onScroll = [this](double offset) {
        tl->isFit = false;
        tl->scrollSec = offset;
        refreshNow();
    };
    zoomSlider = add<LineSlider>();
    zoomSlider->toolTip = "Time zoom (Ctrl+wheel or pinch on the notes); double-click shows the whole song";
    zoomSlider->defaultValue = 0.0;
    zoomSlider->trackColor = 0x6A707B;
    zoomSlider->onChange = [this](double v) {
        if (v <= 0.0) {
            tl->isFit = true;
            refreshNow();
            return;
        }
        zoomTo(kMinPixelsPerSecond * std::pow(kMaxPixelsPerSecond / kMinPixelsPerSecond, v), -1);
    };
}

// ============================================================ layout

Rect MainView::songHeaderRect() const { return {kSidebarWidth, kTopBarHeight, frame().w - kSidebarWidth, kSongHeaderHeight}; }
Rect MainView::statusRect() const { return {kSidebarWidth, frame().h - kStatusHeight, frame().w - kSidebarWidth, kStatusHeight}; }
Rect MainView::noteAreaRect() const {
    const Rect header = songHeaderRect(), status = statusRect();
    return {header.x, header.maxY(), header.w, status.y - header.maxY()};
}

// Left to right: logo, transport, time; right to left: options, MUTE, volume, ORIG/MIDI; the model pill takes what is
// left in the middle. In a narrow window the pill drops its "MODEL:" prefix and the time its "/ length".
void MainView::layoutTopBar(double W) {
    const double y = (kTopBarHeight - kButton) / 2;
    logo->setFrame({kPad, y + 7, 150, 26});
    double x = kPad + 150 + 20;
    for (GlyphButton* b : {rewindButton, playButton, followButton, recordButton}) {
        b->setFrame({x, y, kButton, kButton});
        x += kButton + 6;
    }
    x += 12;
    const bool narrow = W < 1260, tight = W < 1150;
    const double rightBlock = kButton + kGap + (tight ? kButton : 104) + 12 + (tight ? 110 : narrow ? 120 : 150) + 16 + (tight ? 140 : narrow ? 150 : 176) + 16;
    const double timeW = W - kPad - rightBlock - (x + kFullTimeWidth + 12) < kShortPill ? kShortTimeWidth : kFullTimeWidth;
    timeRect_ = {x, y, timeW, kButton};
    x += timeW + 12;
    double right = W - kPad;
    optionsButton->setFrame({right - kButton, y, kButton, kButton});
    right -= kButton + kGap;
    const double muteW = tight ? kButton : 104;  // a tight window shows the speaker only
    muteButton->setTitle(tight ? "" : "MUTE");
    muteButton->setFrame({right - muteW, y, muteW, kButton});
    right -= muteW + 12;
    const double volumeW = tight ? 110 : narrow ? 120 : 150;
    volumeSlider->setFrame({right - volumeW, y, volumeW, kButton});
    right -= volumeW + 16;
    const double mixW = tight ? 140 : narrow ? 150 : 176;
    mixSlider->setFrame({right - mixW, y, mixW, kButton});
    right -= mixW + 16;
    modelPill->setHidden(right - x < kShortPill);
    modelPill->setFrame({x, y, std::min(170.0, right - x), kButton});
}

void MainView::layoutSidebar(double H) {
    instrumentPill->setFrame({kSidebarWidth - kPad - kInstrumentPillW, kTopBarHeight + (kStripTop - 1 - 32) / 2, kInstrumentPillW, 32});
    const double top = kTopBarHeight + kStripTop;
    const double masterY = H - kMasterHeight;
    strips->setFrame({0, top, kSidebarWidth - 1, std::max(0.0, masterY - top)});
    masterMeter->setFrame({kPad, masterY + 40, kSidebarWidth - 2 * kPad, 6});
    const double contentH = double(stripByProgram.size()) * kStripHeight;
    stripScroll_ = std::clamp(stripScroll_, 0.0, std::max(0.0, contentH - strips->frame().h));
    double y = -stripScroll_;
    for (const auto& entry : stripByProgram) {
        entry.second->setFrame({0, y, kSidebarWidth - 1, kStripHeight});
        y += kStripHeight;
    }
}

void MainView::layoutMainArea() {
    const Rect header = songHeaderRect(), area = noteAreaRect(), status = statusRect();
    const double y = header.y + (header.h - kButton) / 2;
    const bool compact = frame().w < 1200;  // the song title keeps some room
    double right = header.maxX() - kPad;
    clearButton->setFrame({right - kButton, y, kButton, kButton});
    right -= kButton + kGap;
    const double dragW = compact ? 160 : 178, exportW = compact ? kButton : 182, tempoW = compact ? 192 : 196;
    dragButton->setFrame({right - dragW, y, dragW, kButton});
    right -= dragW + kGap;
    exportButton->setTitle(compact ? "" : "Export MIDI out");
    exportButton->setFrame({right - exportW, y, exportW, kButton});
    right -= exportW + kGap;
    tempoStepper->setFrame({right - tempoW, y, tempoW, kButton});
    const double waveH = std::min(kWaveHeight, area.h * 0.32);
    wave->setFrame({area.x, area.y, area.w, waveH});
    const double rollY = wave->frame().maxY();
    roll->setFrame({area.x, rollY, area.w, std::max(40.0, area.maxY() - rollY - kScrollHeight)});
    scroll->setFrame({area.x + kKeyboardWidth, roll->frame().maxY(), area.w - kKeyboardWidth, kScrollHeight});
    zoomSlider->setFrame({status.maxX() - 200, status.y + 4, 180, status.h - 8});
    openButton->setFrame({area.midX() - 90, area.midY() + 6, 180, kButton});
}

void MainView::layout() {
    const double W = frame().w, H = frame().h;
    layoutTopBar(W);
    layoutSidebar(H);
    layoutMainArea();
    const Rect area = noteAreaRect();
    banner->setFrame({area.x + 16, area.y + 12, std::max(60.0, area.w - 32), 40});
    diag->setFrame({kSidebarWidth, kTopBarHeight, W - kSidebarWidth, H - kTopBarHeight});
    picker->setFrame({0, kTopBarHeight, W, H - kTopBarHeight});
    about->setFrame(bounds());
}

int MainView::layoutProblems(const char* where) const {
    int problems = 0;
    std::vector<const View*> visible;
    for (const auto& c : children())
        if (!c->hidden() && c.get() != banner && c.get() != diag && c.get() != about && c.get() != picker) visible.push_back(c.get());
    auto describe = [](const Rect& r) { return format("{%.0f, %.0f, %.0f, %.0f}", r.x, r.y, r.w, r.h); };
    for (size_t i = 0; i < visible.size(); ++i) {
        const Rect a = visible[i]->frame();
        if (!bounds().contains(a)) {
            std::printf("     %s: control %zu %s lies outside the window\n", where, i, describe(a).c_str());
            ++problems;
        }
        for (size_t j = i + 1; j < visible.size(); ++j)
            if (a.intersects(visible[j]->frame())) {
                std::printf("     %s: control %zu %s overlaps control %zu %s\n", where, i, describe(a).c_str(), j, describe(visible[j]->frame()).c_str());
                ++problems;
            }
    }
    return problems;
}

// ============================================================ actions

void MainView::setParam(int paramId, float value) {
    bridge->beginEdit(paramId);
    bridge->setParameter(paramId, value);
    bridge->endEdit(paramId);
}

void MainView::showMessage(const std::string& message) {
    transientMessage_ = message;
    transientUntil = nowSeconds() + kMessageSeconds;
    setNeedsDisplay();
}

void MainView::openSongPanel() {
    Host* h = host();
    if (!h) return;
    const std::string path = h->openFileDialog("Choose a song - every instrument is transcribed, drums included", songFileExtensions());
    if (!path.empty()) importSong(path);
}

void MainView::importSong(const std::string& path) {
    if (kernel->isRecording()) {
        showMessage("Stop the recording first");
        return;
    }
    if (!kernel->loadSong(path)) {
        showMessage(std::string("Not a song file - use ") + kSongFormatsText);
        return;
    }
    showMessage("Loading " + fileNameOf(path) + " - you can play it as soon as the waveform appears");
    refreshNow();
}

void MainView::toggleRecord() {
    const bool recording = kernel->param(kParamRecord) >= 0.5f;
    if (!recording) kernel->pause();
    setParam(kParamRecord, recording ? 0.0f : 1.0f);
    showMessage(recording ? "Recording stopped - transcribing it now" : "Recording - play the track in your DAW, press ● again to stop");
    refreshNow();
}

void MainView::togglePlay() {
    if (!kernel->document()) {
        showMessage("Load a song first");
        return;
    }
    kernel->togglePlay();
    refreshNow();
}

void MainView::rewind() {
    kernel->seek(0.0);
    if (!tl->isFit) tl->scrollSec = 0.0;
    refreshNow();
}

void MainView::clearSong() {
    kernel->clearDocument();
    showMessage("Song removed");
    refreshNow();
}

void MainView::seekTo(double sec) {
    kernel->seek(sec);
    refreshNow();
}

void MainView::reportExportError(const std::string& text) {
    kernel->diagnostics().setLastError(text);
    logError(kernel->instanceId(), "MIDI export: %s", text.c_str());
    showBanner(text, NoticeLevel::Error);
}

std::string MainView::exportSummary() const {
    const DocumentPtr doc = kernel->document();
    if (!doc) return {};
    const MixerState mix = kernel->mixer();
    int tracks = 0, notes = 0;
    for (const InstrumentSummary& s : instrumentsIn(doc->notes))
        if (mix.isAudible(s.program)) { ++tracks; notes += s.noteCount; }
    return format("%d notes in %d instrument track%s", notes, tracks, tracks == 1 ? "" : "s");
}

// A file name Windows accepts: no \ / : * ? " < > |.
std::string MainView::midiFileName() const {
    std::string name = kernel->midiFileName();
    for (char& c : name)
        if (std::string("\\/:*?\"<>|").find(c) != std::string::npos) c = '-';
    return name;
}

std::string MainView::writeMidiToMusicFolder() {
    const std::vector<uint8_t> bytes = kernel->buildMidi();
    const DocumentPtr doc = kernel->document();
    if (!doc || doc->notes.empty() || bytes.empty()) {
        showMessage("No notes to export yet");
        return {};
    }
    const std::string dir = midiExportFolder();
    if (!makeDirectories(dir)) {
        reportExportError("The MIDI file could not be written: cannot create " + dir);
        return {};
    }
    // Same name as an existing file gets " 2", " 3", ... so a file the DAW still holds open is never overwritten.
    const std::string name = midiFileName();
    const std::string base = name.size() > 4 ? name.substr(0, name.size() - 4) : name;
    std::string path = joinPath(dir, name);
    for (int n = 2; fileExists(path) && n < 1000; ++n) path = joinPath(dir, base + " " + std::to_string(n) + ".mid");
    std::FILE* f = openFile(path, "wb");
    const bool ok = f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f) std::fclose(f);
    if (!ok) {
        reportExportError("The MIDI file could not be written: " + path);
        return {};
    }
    kernel->diagnostics().setLastMidiPath(path);
    logInfo(kernel->instanceId(), "MIDI export: %s", path.c_str());
    showMessage(exportSummary() + " - drop it into the arrangement for one MIDI track per instrument");
    return path;
}

void MainView::exportMidiWithPanel() {
    const DocumentPtr doc = kernel->document();
    if (!doc || doc->notes.empty()) {
        showMessage("No notes to export yet");
        return;
    }
    Host* h = host();
    if (!h) return;
    const std::vector<uint8_t> bytes = kernel->buildMidi();
    const std::string summary = exportSummary();
    const std::string path = h->saveFileDialog("Save the MIDI file", midiFileName(), "mid");
    if (path.empty()) return;
    std::FILE* f = openFile(path, "wb");
    const bool ok = f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f) std::fclose(f);
    if (ok) {
        kernel->diagnostics().setLastMidiPath(path);
        logInfo(kernel->instanceId(), "MIDI saved: %s", path.c_str());
        showMessage("Saved " + fileNameOf(path) + " (" + summary + ")");
    } else {
        reportExportError("The MIDI file could not be saved: " + path);
    }
}

// Zooms time so that the moment under `x` (note-area pixels; < 0: the centre) stays where it is.
void MainView::zoomTo(double pxPerSec, double x) {
    const double width = roll->frame().w - kKeyboardWidth;
    if (width <= 0) return;
    const double fitPx = tl->contentSec > 0.0 ? width / tl->contentSec : kMinPixelsPerSecond;
    const double target = std::clamp(pxPerSec, std::min(fitPx, kMinPixelsPerSecond), kMaxPixelsPerSecond);
    const double anchor = x < 0 ? width / 2 : x;
    const double anchorSec = tl->timeForX(anchor);
    tl->pxPerSec = target;
    tl->scrollSec = anchorSec - anchor / target;
    tl->isFit = target <= fitPx * 1.0001;
    refreshNow();
}

// Ctrl+wheel (and a touchpad pinch, which Windows sends as Ctrl+wheel) zooms time, Alt+wheel the rows, Shift+wheel
// scrolls time, the plain wheel the rows; a horizontal wheel scrolls time.
bool MainView::handleWheel(const WheelEvent& e, double x) {
    const double dy = e.dy * (e.precise ? 1.0 : kWheelPixelsPerLine);
    const double dx = e.dx * (e.precise ? 1.0 : kWheelPixelsPerLine);
    if (e.modifiers & kControl) {
        zoomTo(tl->pxPerSec * std::exp(e.dy * kWheelZoomStep * (e.precise ? 0.1 : 1.0)), x);
        return true;
    }
    if (e.modifiers & kAlt) {
        tl->rowH = std::clamp(tl->rowH * std::exp(e.dy * kRowZoomStep * (e.precise ? 0.1 : 1.0)), kMinRowHeight, kMaxRowHeight);
        refreshNow();
        return true;
    }
    const double timeDelta = (e.modifiers & kShift) ? dy : dx;
    if (timeDelta != 0.0) {
        tl->isFit = false;
        tl->scrollSec -= timeDelta / tl->pxPerSec;
    }
    if (!(e.modifiers & kShift)) tl->scrollY -= dy;
    refreshNow();
    return true;
}

// The sidebar scrolls its strips with the wheel.
bool MainView::wheel(const WheelEvent& e) {
    if (e.at.x >= kSidebarWidth) return false;
    stripScroll_ -= e.dy * (e.precise ? 1.0 : kWheelPixelsPerLine * 2);
    layout();
    setNeedsDisplay();
    return true;
}

bool MainView::keyDown(const KeyEvent& e) {
    if (e.key == Key::Space) { togglePlay(); return true; }
    if (e.key == Key::Return || e.key == Key::Home) { rewind(); return true; }
    if ((e.modifiers & kControl) && e.character == U'o') { openSongPanel(); return true; }
    if ((e.modifiers & kControl) && e.character == U'e') { exportMidiWithPanel(); return true; }
    return false;
}

// ---- choices: model size and instruments ----

bool MainView::canReanalyse() const { return doc_ && doc_->audio && !kernel->isRecording(); }

void MainView::showModelMenu() {
    Host* h = host();
    if (!h) return;
    std::vector<std::string> items{"Transcription model"};
    std::vector<int> checked{0};
    std::vector<bool> enabled{false};
    const ModelSize current = modelSize();
    for (int i = 0; i < kNumModelSizes; ++i) {
        const ModelSizeInfo& info = modelSizeInfo(ModelSize(i));
        const std::string where = isModelAvailable(ModelSize(i)) ? "on this PC" : std::string("downloads ") + info.downloadText;
        items.push_back(std::string(info.label) + "  -  " + info.character + "  (" + where + ")");
        checked.push_back(ModelSize(i) == current);
        enabled.push_back(true);
    }
    items.push_back("-");
    checked.push_back(0);
    enabled.push_back(false);
    items.push_back("Runs on this PC. Weights CC BY-NC 4.0 (non-commercial use)");
    checked.push_back(0);
    enabled.push_back(false);
    h->showMenu(items, checked, enabled, modelPill, [this](int index) {
        if (index >= 1 && index <= kNumModelSizes) chooseModelSize(index - 1);
    });
}

void MainView::chooseModelSize(int size) {
    if (size < 0 || size >= kNumModelSizes) return;
    const ModelSize chosen = ModelSize(size);
    if (chosen == modelSize()) return;
    setModelSize(chosen);
    const ModelSizeInfo& info = modelSizeInfo(chosen);
    logInfo(kernel->instanceId(), "model size chosen: %s", info.id);
    if (canReanalyse() && kernel->reanalyse()) showMessage(format("Analysing again with the %s model", info.label));
    else showMessage(format("The %s model transcribes the next song", info.label));
    refreshNow();
}

void MainView::showInstrumentPicker() {
    picker->applyTitle = "Apply";
    picker->showWithSelection(kernel->instrumentSelection(), kernel->modelFocus());
}

// Without focus a new selection only filters the full analysis (at once); a new focus needs the model again.
void MainView::applyInstrumentSelection(const std::vector<int>& programs, bool isFocused) {
    kernel->setInstrumentSelection(programs);
    kernel->setModelFocus(isFocused);
    const std::vector<int> selection = kernel->instrumentSelection();
    const std::string summary = selectionSummary(selection);
    if (canReanalyse() && kernel->needsReanalysis() && kernel->reanalyse())
        showMessage(isFocused && !selection.empty() ? "Analysing again, listening only for " + summary : "Analysing again with every instrument");
    else showMessage("Showing " + summary);
    refreshNow();
}

// ---- strips ----

void MainView::rebuildStripsIfNeeded() {
    std::set<int> wanted;
    if (doc_)
        for (const InstrumentSummary& s : instrumentsIn(doc_->notes)) wanted.insert(s.program);
    std::set<int> shown;
    for (const auto& entry : stripByProgram) shown.insert(entry.first);
    if (wanted == shown) return;
    for (auto it = stripByProgram.begin(); it != stripByProgram.end();) {
        if (wanted.count(it->first)) { ++it; continue; }
        strips->removeChild(it->second);
        it = stripByProgram.erase(it);
    }
    auto k = kernel;
    for (int program : wanted) {
        if (stripByProgram.count(program)) continue;
        InstrumentStrip* strip = strips->add<InstrumentStrip>(program);
        strip->onMixChange = [this, k](int p, InstrumentMix mix) {
            k->setInstrumentMix(p, mix);
            refreshNow();
        };
        stripByProgram[program] = strip;
    }
    layout();
}

void MainView::updateStrips() {
    if (!doc_ || stripByProgram.empty()) return;
    const MixerState mix = kernel->mixer();
    for (const InstrumentSummary& s : instrumentsIn(doc_->notes)) {
        const auto it = stripByProgram.find(s.program);
        if (it == stripByProgram.end()) continue;
        InstrumentStrip* strip = it->second;
        int lo = 0, hi = 0;
        if (s.program == kDrumProgram) strip->setInfo(format("%d hits · kit map", s.noteCount));
        else if (pitchRangeOf(doc_->notes, s.program, &lo, &hi))
            strip->setInfo(format("%d notes · %s-%s", s.noteCount, noteName(lo).c_str(), noteName(hi).c_str()));
        strip->setMix(mix.get(s.program));
        strip->setAudible(mix.isAudible(s.program));
        strip->setLevel(kernel->instrumentLevel(s.program));
    }
}

// ============================================================ system: notices, timer, diagnostics, settings

void MainView::showBanner(const std::string& text, NoticeLevel level) { banner->show(text, level); }

void MainView::pollNotices() {
    Notice n;
    while (kernel->diagnostics().popNotice(&n)) showBanner(n.text, n.level);
}

// 30 Hz while something moves (playback, transcription, recording, a meter falling back, a fade), 5 Hz otherwise.
void MainView::updateTimer() {
    Host* h = host();
    if (!h || !h->hwnd() || isShutDown_) return;
    const bool active = kernel->isPlaying() || kernel->isWorking() || kernel->isRecording() || kernel->masterLevel() > 1e-4f ||
                        (doc_ && doc_->transcription.isActive()) || (!about->hidden() && about->opacity != (about->isShowing() ? 1.0 : 0.0));
    const double hz = active ? kActiveHz : kIdleHz;
    if (hz == tickHz_) return;
    tickHz_ = hz;
    h->setTimer(hz, [this] {
        banner->tick();
        about->tick();
        refreshNow();
    });
}

void MainView::toggleDiagnostics() {
    if (about->isShowing()) about->dismiss();
    diag->setHidden(!diag->hidden());
    updateDiagnostics();
}

void MainView::showAbout() { about->show(); }

void MainView::updateDiagnostics() {
    const double now = nowSeconds();
    Host* h = host();
    const unsigned long draws = h ? h->drawCount() : 0;
    if (lastFpsTime_ == 0) { lastFpsTime_ = now; lastDrawCount_ = draws; }
    if (now - lastFpsTime_ >= 1.0) {
        fps_ = double(draws - lastDrawCount_) / (now - lastFpsTime_);
        lastDrawCount_ = draws;
        lastFpsTime_ = now;
    }
    if (diag->hidden()) return;
    DiagnosticsSnapshot d = kernel->diagnosticsSnapshot();
    d.muscriptorEngine = transcriberStatus();
    d.uiFps = fps_;
    d.uiFrameMs = h ? h->lastFrameMs() : 0.0;
    diag->update(d);
}

void MainView::restoreUiSettings() {
    const UiSettings s = bridge->uiSettings();
    tl->isFit = s.pixelsPerSecond <= 0.0;
    if (!tl->isFit) tl->pxPerSec = s.pixelsPerSecond;
    tl->rowH = s.rowHeight;
    tl->scrollSec = s.scrollSec;
    tl->follow = s.followPlayhead;
    if (s.scrollY >= 0.0) tl->scrollY = s.scrollY;
    storedUi_ = s;
}

void MainView::storeUiSettingsIfChanged() {
    UiSettings s = storedUi_;
    s.pixelsPerSecond = tl->isFit ? 0.0 : tl->pxPerSec;
    s.rowHeight = tl->rowH;
    s.scrollSec = tl->scrollSec;
    s.scrollY = tl->scrollY;
    s.followPlayhead = tl->follow;
    s.width = int(std::lround(frame().w));
    s.height = int(std::lround(frame().h));
    s = sanitized(s);
    if (s == storedUi_) return;
    storedUi_ = s;
    bridge->storeUiSettings(s);
}

// ============================================================ refresh

std::string MainView::modelPillText(uint32_t* color) const {
    const std::string status = transcriberStatus();
    *color = 0;
    if (status.rfind("model downloading", 0) == 0) {
        const size_t open = status.find('('), percent = status.find('%');
        *color = 0x9DB8FF;
        if (open != std::string::npos && percent != std::string::npos && percent > open) {
            std::string number = status.substr(open + 1, percent - open - 1);
            while (!number.empty() && number.back() == ' ') number.pop_back();
            return "MODEL: " + number + "%";
        }
        return "MODEL: DOWNLOADING";
    }
    if (status == "ready" || status == "not loaded yet" || status == "model not downloaded yet") return upper(std::string("MODEL: ") + modelSizeInfo(modelSize()).label);
    *color = 0xFFB35C;
    return "MODEL: OFFLINE";
}

// The vertical scroll that centres the notes (or C4 without notes).
void MainView::centreRowsOnDocument() {
    double sum = 0.0;
    int count = 0;
    if (doc_)
        for (const NoteEvent& n : doc_->notes)
            if (n.program != kDrumProgram) { sum += n.pitch; ++count; }
    const double centre = count > 0 ? sum / count : 60.0;
    const double height = roll->frame().h;
    tl->scrollY = std::clamp((kMaxNote + 0.5 - centre) * tl->rowH - height / 2.0, 0.0, std::max(0.0, kNumNotes * tl->rowH - height));
}

void MainView::updateTimeline(bool isRecording, double playhead) {
    const double width = roll->frame().w - kKeyboardWidth;
    tl->contentSec = doc_ ? doc_->lengthSec : 0.0;
    if (isRecording) {
        tl->contentSec = std::max(10.0, kernel->recordedSeconds() * 1.1);
        tl->fit(width);
    } else if (tl->isFit) {
        tl->fit(width);
    } else if (kernel->isPlaying() && tl->follow) {
        const double visible = tl->visibleSec(width);
        if (playhead > tl->scrollSec + kFollowEdge * visible || playhead < tl->scrollSec) tl->scrollSec = playhead - kFollowJump * visible;
    }
    tl->clampScroll(width);
    const double maxY = std::max(0.0, kNumNotes * tl->rowH - roll->frame().h);
    tl->scrollY = std::clamp(tl->scrollY, 0.0, maxY);
    scroll->set(std::max(tl->contentSec, tl->visibleSec(width)), tl->visibleSec(width), tl->scrollSec);
    if (!zoomSlider->isDragging())
        zoomSlider->setValue(std::log(tl->pxPerSec / kMinPixelsPerSecond) / std::log(kMaxPixelsPerSecond / kMinPixelsPerSecond));
}

void MainView::updateTransport(bool isRecording) {
    const bool hasSong = doc_ && doc_->lengthSec > 0.0;
    playButton->setOn(kernel->isPlaying());
    playButton->setEnabled(hasSong && !isRecording);
    rewindButton->setEnabled(hasSong && !isRecording);
    recordButton->setOn(isRecording);
    followButton->setOn(tl->follow);
    muteButton->setOn(kernel->param(kParamMuteInput) >= 0.5f);
    if (!mixSlider->isDragging()) mixSlider->setValue(kernel->param(kParamMix));
    if (!volumeSlider->isDragging()) volumeSlider->setValue(kernel->param(kParamVolume));
    uint32_t pillColor = 0;
    std::string pillText = modelPillText(&pillColor);
    if (modelPill->frame().w < kFullModelPill && pillText.rfind("MODEL: ", 0) == 0) pillText = pillText.substr(7);  // narrow window
    modelPill->setText(pillText);
    modelPill->textColor = pillColor;
    const std::vector<int> selection = kernel->instrumentSelection();
    instrumentPill->setText(selection.empty() ? "ALL" : upper(selectionSummary(selection)));
    instrumentPill->textColor = selection.empty() ? 0 : 0x2EE6C5;
    const bool hasNotes = doc_ && !doc_->notes.empty();
    dragButton->setEnabled(hasNotes);
    exportButton->setEnabled(hasNotes);
    clearButton->setEnabled(doc_ != nullptr || kernel->isWorking());
    tempoStepper->setValue(std::round(kernel->exportBpm() * 10.0) / 10.0);
    masterMeter->setLevel(kernel->masterLevel());
}

void MainView::refreshNow() {
    doc_ = kernel->document();
    const bool isRecording = kernel->isRecording();
    const double playhead = kernel->positionSec();
    const uint64_t docId = doc_ ? doc_->id : 0;
    if (docId != shownDocId_) {  // a new song or recording: fit it and centre the rows
        shownDocId_ = docId;
        tl->isFit = true;
        centreRowsOnDocument();
    }
    const bool showContent = doc_ != nullptr || isRecording;
    wave->setHidden(!showContent);
    roll->setHidden(!showContent || isRecording);
    scroll->setHidden(!showContent || isRecording);
    openButton->setHidden(showContent);
    updateTimeline(isRecording, playhead);
    wave->update(doc_, kernel->recordingView(), isRecording, playhead);
    if (!roll->hidden()) roll->update(doc_, kernel->mixer(), playhead);
    updateTransport(isRecording);
    rebuildStripsIfNeeded();
    updateStrips();
    setNeedsDisplay();  // time display, headers, status, drop zone
    pollNotices();
    updateDiagnostics();
    storeUiSettingsIfChanged();
    updateTimer();
}

// ============================================================ drawing

void MainView::drawTopBar(Gfx& g) {
    const double W = frame().w;
    g.fillRect({0, 0, W, kTopBarHeight}, hex(0x1A1C20));
    g.fillRect({0, kTopBarHeight - 1, W, 1}, kBorder());
    const bool isRecording = kernel->isRecording();
    const std::string now = clockText(isRecording ? kernel->recordedSeconds() : kernel->positionSec());
    const std::string total = "/ " + clockText(doc_ ? doc_->lengthSec : 0.0);
    const Font big = monoFont(22, Weight::Medium), small = monoFont(15);
    const double w = g.textWidth(now, big);
    g.text(now, {timeRect_.x, timeRect_.y, w + 4, timeRect_.h}, big, isRecording ? kRecord() : kText());
    if (timeRect_.w < w + 10 + g.textWidth(total, small)) return;  // a narrow window shows the position only
    g.text(total, {timeRect_.x + w + 10, timeRect_.y + 2, 140, timeRect_.h}, small, kDim());
}

void MainView::drawSidebar(Gfx& g) {
    const Rect side{0, kTopBarHeight, kSidebarWidth, frame().h - kTopBarHeight};
    g.fillRect(side, hex(0x151619));
    g.fillRect({kSidebarWidth - 1, side.y, 1, side.h}, kBorder());
    g.fillRect({0, side.y + 52, kSidebarWidth, 1}, kBorder());
    const Font heading = uiFont(12, Weight::Semibold);
    g.text("INSTRUMENTS", {24, side.y, 200, 52}, heading, kDim(), Align::Left, 2.0);
    const int count = int(stripByProgram.size());
    const double countX = 24 + g.textWidth("INSTRUMENTS", heading, 2.0) + 8;
    if (count > 0 && countX + g.textWidth(std::to_string(count), monoFont(12)) + 4 < instrumentPill->frame().x)  // never under the pill
        g.text(std::to_string(count), {countX, side.y, 36, 52}, monoFont(12), kText());
    if (count == 0) {
        const std::string hint = doc_ && doc_->transcription.isActive() ? "Instruments appear here as the\nmodel finds them."
                                                                        : "Load a song: every instrument the\nmodel finds gets its own strip.";
        g.textWrapped(hint, {24, side.y + 72, kSidebarWidth - 48, 60}, uiFont(12), hex(0x6A707B));
    }
    const double masterY = side.maxY() - kMasterHeight;
    g.fillRect({0, masterY, kSidebarWidth - 1, kMasterHeight}, hex(0x151619));
    g.fillRect({0, masterY, kSidebarWidth - 1, 1}, kBorder());
    g.text("MASTER", {24, masterY + 12, 200, 20}, uiFont(12, Weight::Semibold), kDim(), Align::Left, 2.0);
}

void MainView::drawSongHeader(Gfx& g) {
    const Rect r = songHeaderRect();
    g.fillRect(r, hex(0x1A1C20));
    g.fillRect({r.x, r.maxY() - 1, r.w, 1}, kBorder());
    std::string title = doc_ ? songStem(doc_->sourceName) : "No song loaded";
    if (kernel->isRecording()) title = "Recording…";
    const double maxW = tempoStepper->frame().x - r.x - 40;
    g.text(title, {r.x + 24, r.y, maxW, r.h}, uiFont(19, Weight::Semibold), doc_ ? kText() : kDim());
}

void MainView::drawDropZone(Gfx& g) {
    const Rect area = noteAreaRect();
    g.fillRect(area, hex(0x17191D));
    const Rect zone = area.inset(40, 40);
    Path dashed;  // rounded rect, radius 14
    const double r = 14;
    dashed.moveTo(zone.x + r, zone.y);
    dashed.lineTo(zone.maxX() - r, zone.y);
    dashed.curveTo(zone.maxX() - r * 0.45, zone.y, zone.maxX(), zone.y + r * 0.45, zone.maxX(), zone.y + r);
    dashed.lineTo(zone.maxX(), zone.maxY() - r);
    dashed.curveTo(zone.maxX(), zone.maxY() - r * 0.45, zone.maxX() - r * 0.45, zone.maxY(), zone.maxX() - r, zone.maxY());
    dashed.lineTo(zone.x + r, zone.maxY());
    dashed.curveTo(zone.x + r * 0.45, zone.maxY(), zone.x, zone.maxY() - r * 0.45, zone.x, zone.maxY() - r);
    dashed.lineTo(zone.x, zone.y + r);
    dashed.curveTo(zone.x, zone.y + r * 0.45, zone.x + r * 0.45, zone.y, zone.x + r, zone.y);
    dashed.close();
    if (isDropTarget_) g.fillRounded(zone, 14, hex(0x5B8CFF, 0.08));
    g.strokePath(dashed, isDropTarget_ ? hex(0x5B8CFF) : hex(0x3A3F48), 1.5, false, {8, 6});
    const double cy = zone.midY();
    g.text("Drop a song here", {zone.x, cy - 92, zone.w, 34}, uiFont(26, Weight::Semibold), kText(), Align::Center);
    std::string formats = kSongFormatsText;
    for (size_t pos; (pos = formats.find(", ")) != std::string::npos;) formats.replace(pos, 2, " · ");
    for (size_t pos; (pos = formats.find(" or ")) != std::string::npos;) formats.replace(pos, 4, " · ");
    g.text(formats + ", up to 10 minutes", {zone.x, cy - 52, zone.w, 20}, uiFont(13), kDim(), Align::Center);
    g.text("Every instrument is transcribed - drums included - and you can play the song while the notes appear.", {zone.x, cy - 30, zone.w, 20},
           uiFont(13), kDim(), Align::Center);
    g.text("Or press  ●  to record what plays through this track.", {zone.x, cy + 76, zone.w, 20}, uiFont(12), hex(0x6A707B), Align::Center);
}

void MainView::drawRecordingHint(Gfx& g) {
    const Rect area = noteAreaRect();
    const Rect r{area.x, wave->frame().maxY(), area.w, area.maxY() - wave->frame().maxY()};
    g.fillRect(r, hex(0x17191D));
    const double sec = kernel->recordedSeconds();
    g.text(format("Recording %d:%02d - press ● again to stop; the recording is transcribed then", int(sec) / 60, int(sec) % 60),
           {r.x, r.midY() - 12, r.w, 24}, uiFont(15, Weight::Semibold), kRecord(), Align::Center);
}

std::string MainView::statusText() const {
    if (!transientMessage_.empty() && nowSeconds() < transientUntil) return transientMessage_;
    if (!doc_) return kernel->isRecording() ? "Recording the input of this track" : "Drop a song on the window or click Open";
    const std::vector<InstrumentSummary> instruments = instrumentsIn(doc_->notes);
    std::vector<std::string> parts;
    parts.push_back(format("%zu instrument%s", instruments.size(), instruments.size() == 1 ? "" : "s"));
    parts.push_back(format("%zu notes", doc_->notes.size()));
    parts.push_back(format("%s model", modelSizeInfo(modelSize()).label));
    const std::vector<int> selection = kernel->instrumentSelection();
    if (!selection.empty()) parts.push_back(std::string(kernel->modelFocus() ? "listening for " : "showing ") + selectionSummary(selection));
    int lo = 127, hi = 0;
    for (const NoteEvent& n : doc_->notes)
        if (n.program != kDrumProgram) { lo = std::min(lo, n.pitch); hi = std::max(hi, n.pitch); }
    if (lo <= hi) parts.push_back(noteName(lo) + " - " + noteName(hi));
    parts.push_back(format("%.2f s", doc_->lengthSec));
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? "   ·   " : "") + parts[i];
    return out;
}

void MainView::drawStatusBar(Gfx& g) {
    const Rect r = statusRect();
    g.fillRect(r, hex(0x1A1C20));
    g.fillRect({r.x, r.y, r.w, 1}, kBorder());
    const Transcription t = doc_ ? doc_->transcription : Transcription{};
    double right = r.maxX() - 220;  // the zoom slider sits at the right end
    if (t.isActive()) {
        const Rect bar{right - 180, r.midY() - 3, 160, 6};
        g.fillRounded(bar, 3, hex(0x2B2E33));
        g.fillRounded({bar.x, bar.y, bar.w * std::clamp(double(t.progress), 0.0, 1.0), bar.h}, 3, hex(0x5B8CFF));
        std::string label = t.phase == TranscriptionPhase::Loading ? "Loading" : format("Transcribing %d %%", int(t.progress * 100.0f));
        if (!t.message.empty()) label = "Waiting for the model";
        g.text(label, {bar.x - 190, r.y, 180, r.h}, uiFont(12, Weight::Semibold), hex(0x9DB8FF), Align::Right);
        right = bar.x - 200;
    } else if (t.phase == TranscriptionPhase::Failed) {
        g.text("Transcription unavailable: " + t.message, {right - 420, r.y, 400, r.h}, uiFont(12, Weight::Semibold), hex(0xFFB35C), Align::Right);
        right -= 420;
    } else if (t.phase == TranscriptionPhase::Cancelled) {
        g.text("Transcription stopped - the notes so far are kept", {right - 360, r.y, 340, r.h}, uiFont(12), kDim(), Align::Right);
        right -= 360;
    }
    g.text(statusText(), {r.x + 24, r.y, std::max(0.0, right - r.x - 24), r.h}, monoFont(12, Weight::Regular), kDim(), Align::Left, 0.3);
}

void MainView::draw(Gfx& g) {
    g.fillRect(bounds(), kBg());
    drawTopBar(g);
    drawSidebar(g);
    drawSongHeader(g);
    if (!doc_ && !kernel->isRecording()) drawDropZone(g);
    else if (kernel->isRecording()) drawRecordingHint(g);
    drawStatusBar(g);
}

}  // namespace ttr::win
