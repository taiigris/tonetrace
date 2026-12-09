// Root view of the Windows editor (port of TTRMainView*.mm): transport bar, instrument sidebar, song header, waveform
// lane, piano roll, status bar and the overlays. One refresh tick reads the kernel and updates every part.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ui/TTRHostBridge.h"
#include "ui/TTRTimeline.h"
#include "ui/win/Logo.h"
#include "ui/win/NoteViews.h"
#include "ui/win/Panels.h"
#include "ui/win/Widgets.h"

namespace ttr::win {

constexpr double kDefaultWidth = 1280, kDefaultHeight = 800, kMinimumWidth = 1024, kMinimumHeight = 640;
constexpr double kTopBarHeight = 72, kSidebarWidth = 300, kSongHeaderHeight = 64, kWaveHeight = 168, kStatusHeight = 36, kScrollHeight = 10,
                 kMasterHeight = 64;

class MainView : public View {
public:
    explicit MainView(std::shared_ptr<TTRHostBridge> bridge);
    ~MainView() override;

    // Call once the view sits in a Host (window or offscreen): drop handling, timer.
    void attached();
    void refreshNow();  // one UI update tick (also used by the tools)
    void shutdown();    // stops the timer; the view stays drawable

    // ---- actions (public for the tests, like the Cocoa view's methods) ----
    void openSongPanel();
    void importSong(const std::string& path);
    void toggleRecord();
    void togglePlay();
    void rewind();
    void clearSong();
    std::string writeMidiToMusicFolder();  // the file for Drag MIDI out, empty on failure
    void exportMidiWithPanel();
    void seekTo(double sec);
    bool handleWheel(const WheelEvent& e, double noteAreaX);
    void zoomTo(double pxPerSec, double aroundX);
    void showModelMenu();
    void chooseModelSize(int size);
    void showInstrumentPicker();
    void applyInstrumentSelection(const std::vector<int>& programs, bool isFocused);
    void toggleDiagnostics();
    void showAbout();
    void showMessage(const std::string& message);
    void showBanner(const std::string& text, NoticeLevel level);

    // ---- View ----
    void layout() override;
    void draw(Gfx& g) override;
    bool keyDown(const KeyEvent& e) override;
    bool wheel(const WheelEvent& e) override;

    // ---- parts (public for the tests) ----
    std::shared_ptr<TTRHostBridge> bridge;
    std::shared_ptr<TonetraceKernel> kernel;
    std::shared_ptr<TTRTimeline> tl;
    LogoView* logo;
    GlyphButton *rewindButton, *playButton, *followButton, *recordButton, *muteButton, *optionsButton;
    Pill* modelPill;
    LineSlider *mixSlider, *volumeSlider;
    Pill* instrumentPill;
    StripList* strips;
    std::map<int, InstrumentStrip*> stripByProgram;
    Meter* masterMeter;
    Stepper* tempoStepper;
    GlyphButton *openButton, *exportButton, *clearButton;
    DragButton* dragButton;
    WaveLane* wave;
    PianoRoll* roll;
    ScrollBar* scroll;
    LineSlider* zoomSlider;
    Banner* banner;
    DiagnosticsPanel* diag;
    InstrumentPicker* picker;
    AboutPanel* about;
    double transientUntil = 0.0;

    Rect songHeaderRect() const;
    Rect statusRect() const;
    Rect noteAreaRect() const;
    // Every visible control inside the window, no two visible siblings overlapping (overlays excluded): the number
    // of problems, each printed with `where`.
    int layoutProblems(const char* where) const;

private:
    void buildTopBar();
    void buildSidebar();
    void buildMainArea();
    void layoutTopBar(double W);
    void layoutSidebar(double H);
    void layoutMainArea();
    void setParam(int paramId, float value);
    std::string modelPillText(uint32_t* color) const;
    void centreRowsOnDocument();
    void updateTimeline(bool isRecording, double playhead);
    void updateTransport(bool isRecording);
    void rebuildStripsIfNeeded();
    void updateStrips();
    void pollNotices();
    void updateTimer();
    void updateDiagnostics();
    void restoreUiSettings();
    void storeUiSettingsIfChanged();
    void reportExportError(const std::string& text);
    std::string exportSummary() const;
    std::string midiFileName() const;
    bool canReanalyse() const;
    std::string statusText() const;
    void drawTopBar(Gfx& g);
    void drawSidebar(Gfx& g);
    void drawSongHeader(Gfx& g);
    void drawDropZone(Gfx& g);
    void drawRecordingHint(Gfx& g);
    void drawStatusBar(Gfx& g);

    Rect timeRect_;
    double stripScroll_ = 0.0;
    DocumentPtr doc_;
    uint64_t shownDocId_ = UINT64_MAX;
    bool isDropTarget_ = false;
    std::string transientMessage_;
    double tickHz_ = 0.0;
    unsigned long lastDrawCount_ = 0;
    double lastFpsTime_ = 0.0, fps_ = 0.0;
    UiSettings storedUi_;
    bool isShutDown_ = false;
};

}  // namespace ttr::win
