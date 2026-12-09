// UI interaction test for the Windows editor (port of tools/uitest.mm): drives the real MainView (real kernel, the demo
// song through a fake model) with synthetic mouse, wheel and key events through the Host: load, play while the notes
// arrive, strips per instrument, mute / solo / fader, seek, zoom, export tempo, model size and instrument choice
// (keep / focus), mute input, record, clear, diagnostics, About, banners, Drag MIDI out's file, and a layout check at
// the default and the minimum size.
#include <windows.h>
#include <objbase.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "TestDemoSong.h"
#include "TestKernel.h"
#include "core/Instruments.h"
#include "core/Platform.h"
#include "core/Version.h"
#include "midi/MidiFileWriter.h"
#include "ui/win/MainView.h"

using namespace ttr;
using namespace ttr::win;

namespace {

int gFailures = 0;

void check(bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++gFailures;
}

InstrumentStrip* stripFor(MainView* view, int program) {
    const auto it = view->stripByProgram.find(program);
    return it == view->stripByProgram.end() ? nullptr : it->second;
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    demo::installDecoder();
    auto model = std::make_shared<tk::FakeTranscriber>(demo::chunks(), true);
    setTranscriber(model);
    auto kernel = std::make_shared<TonetraceKernel>();
    kernel->prepare(tk::kRate, tk::kBlock);
    kernel->setHostTransport(124.0, 0.0);
    auto root = std::make_unique<MainView>(std::make_shared<DirectHostBridge>(kernel));
    MainView* view = root.get();
    Host host(std::move(root));
    host.resize(kDefaultWidth, kDefaultHeight);
    view->attached();
    view->refreshNow();
    const std::string tmp = joinPath(std::getenv("TEMP") ? std::getenv("TEMP") : ".", "tonetrace_uitest.png");

    std::printf("empty window\n");
    check(!view->openButton->hidden() && view->wave->hidden() && view->roll->hidden(), "without a song: the drop zone with Open, no waveform, no piano roll");
    check(!view->playButton->isEnabled && !view->dragButton->isEnabled && !view->exportButton->isEnabled, "play and the MIDI export are inactive");
    check(view->stripByProgram.empty(), "no instrument strips yet");
    check(view->layoutProblems("empty 1280x800") == 0, "layout: nothing overlaps, everything inside the window (empty, 1280 x 800)");
    check(host.writePng(tmp), "the empty editor renders (Direct2D, offscreen)");

    std::printf("loading: playable before the notes\n");
    view->importSong("C:\\demo\\Night Drive.wav");
    check(tk::waitFor([&] { return kernel->document() && kernel->document()->audio; }), "the song is decoded and shown");
    view->refreshNow();
    check(!view->wave->hidden() && !view->roll->hidden() && view->openButton->hidden(), "waveform and piano roll replace the drop zone");
    check(view->playButton->isEnabled && kernel->document()->notes.empty(), "Play is active although no note is known yet");
    host.clickCentre(view->playButton);
    check(kernel->isPlaying() && view->playButton->isOn, "the play button starts the playback");
    tk::run(*kernel, tk::silence(40));
    check(kernel->positionSec() > 0.4, "the playhead moves while the model works");
    host.sendKey({Key::Space, 0, 0});
    check(!kernel->isPlaying(), "Space pauses");
    host.sendKey({Key::Space, 0, 0});
    check(kernel->isPlaying(), "Space plays again");
    host.sendKey({Key::Return, 0, 0});
    check(kernel->positionSec() < 0.05, "Return goes back to the start");

    std::printf("notes arrive step by step\n");
    model->release();
    check(tk::waitFor([&] { return kernel->document()->notes.size() > 20; }), "the first chunk's notes are in the document");
    view->refreshNow();
    check(view->stripByProgram.size() >= 3, "strips appear for the instruments found so far");
    check(kernel->document()->transcription.isActive(), "the transcription is still running");
    model->releaseAll();
    check(tk::waitFor([&] { return kernel->document()->transcription.phase == TranscriptionPhase::Done; }), "the transcription finishes");
    view->refreshNow();
    check(view->stripByProgram.size() == 5 && stripFor(view, kDrumProgram) && stripFor(view, 33) && stripFor(view, 52), "five strips: guitar, bass, voice, pad, drums");
    check(stripFor(view, 33)->info.rfind("32 notes", 0) == 0 && stripFor(view, kDrumProgram)->info.find("hits") != std::string::npos,
          "strips name their notes and hits");
    check(view->dragButton->isEnabled && view->exportButton->isEnabled, "the MIDI export is active");
    check(view->layoutProblems("song 1280x800") == 0, "layout with a song (1280 x 800)");

    std::printf("mixer\n");
    InstrumentStrip* pad = stripFor(view, 88);
    host.clickCentre(pad->muteToggle());
    check(kernel->mixer().get(88).mute && !kernel->mixer().isAudible(88), "M mutes the instrument");
    view->refreshNow();
    check(!pad->isAudible, "the muted strip is dimmed");
    check(parseMidiFile(kernel->buildMidi()).tracks == 5, "the export leaves the muted instrument out (4 tracks + tempo)");
    host.clickCentre(pad->muteToggle());
    check(!kernel->mixer().get(88).mute && parseMidiFile(kernel->buildMidi()).tracks == 6, "M again unmutes: five instrument tracks");
    host.clickCentre(stripFor(view, 33)->soloToggle());
    view->refreshNow();
    check(kernel->mixer().isAudible(33) && !kernel->mixer().isAudible(26) && !stripFor(view, 26)->isAudible, "S solos the bass, the others dim");
    host.clickCentre(stripFor(view, 33)->soloToggle());
    check(kernel->mixer().isAudible(26), "S again ends the solo");
    {
        LineSlider* fader = stripFor(view, 26)->fader();
        const Rect f = fader->frame();
        host.click(fader, {f.w * 0.2, f.h / 2});
        check(kernel->mixer().get(26).gain < 0.4f, "a click on a strip's fader lowers the instrument");
        host.sendMouseDown(fader->toWindow({f.w / 2, f.h / 2}), 0, 2);
        host.sendMouseUp(fader->toWindow({f.w / 2, f.h / 2}));
        check(std::fabs(kernel->mixer().get(26).gain - kUnityFader) < 1e-6f, "a double-click resets it to 0 dB");
    }

    std::printf("model size and instruments\n");
    check(view->modelPill->text == "MODEL: MEDIUM" && view->instrumentPill->text == "ALL", "the pills name the model and \"all\" instruments");
    setTranscriberLoader([model](std::string*) -> std::shared_ptr<NoteTranscriber> { return model; });  // any size: the demo model
    const int callsBefore = model->callCount();
    view->chooseModelSize(int(ModelSize::Small));
    check(modelSize() == ModelSize::Small && view->modelPill->text == "MODEL: SMALL", "choosing Small switches the model");
    check(tk::waitFor([&] { return model->callCount() == callsBefore + 1 && kernel->document()->transcription.phase == TranscriptionPhase::Done; }),
          "a loaded song is analysed again with the new model");
    view->chooseModelSize(int(ModelSize::Medium));
    tk::waitIdle(*kernel);
    InstrumentPicker* picker = view->picker;
    host.clickCentre(view->instrumentPill);
    check(picker->isShowing() && picker->selection().empty() && !picker->isFocused, "the instrument pill opens the picker with every instrument");
    host.writePng(tmp);  // lays out the picker's hit areas like a real frame
    picker->selectAll(false);
    picker->toggleProgram(33);
    picker->toggleFamilyOf(kDrumProgram);
    check(picker->selection() == std::vector<int>({33, kDrumProgram}), "single instruments and families toggle");
    const int callsKeep = model->callCount();
    picker->apply();
    view->refreshNow();
    check(!picker->isShowing() && kernel->instrumentSelection() == std::vector<int>({33, kDrumProgram}) && !kernel->isWorking() && model->callCount() == callsKeep,
          "keeping bass and drums applies at once, without a new analysis");
    check(view->stripByProgram.size() == 2 && view->instrumentPill->text == "BASS + DRUMS", "only their strips remain, the pill names them");
    check(parseMidiFile(kernel->buildMidi()).tracks == 3, "the export holds the two kept instruments");
    host.clickCentre(view->instrumentPill);
    picker->setFocused(true);
    picker->apply();
    check(kernel->modelFocus() && tk::waitFor([&] { return model->callCount() == callsKeep + 1 && !kernel->isWorking(); }) &&
              model->programsAsked() == std::vector<int>({33, kDrumProgram}),
          "with focus the model is asked again, for bass and drums only");
    host.clickCentre(view->instrumentPill);
    host.writePng(tmp);
    host.sendMouseDown(picker->toWindow({4, 4}));
    host.sendMouseUp(picker->toWindow({4, 4}));
    check(!picker->isShowing(), "a click beside the panel closes the picker unchanged");
    host.clickCentre(view->instrumentPill);
    check(host.sendKey({Key::Escape, 0, 0}) && !picker->isShowing() && kernel->modelFocus(), "Escape closes it unchanged");
    host.clickCentre(view->instrumentPill);
    picker->selectAll(true);
    picker->setFocused(false);
    picker->apply();
    check(tk::waitFor([&] { return model->callCount() == callsKeep + 2 && !kernel->isWorking(); }) && model->programsAsked().empty(),
          "back to every instrument: the model hears everything again");
    view->refreshNow();
    check(view->stripByProgram.size() == 5 && view->instrumentPill->text == "ALL", "all five strips are back");
    setTranscriberLoader(nullptr);
    setTranscriber(model);

    std::printf("seek, zoom, scroll\n");
    PianoRoll* roll = view->roll;
    const double noteW = roll->frame().w - kKeyboardWidth;
    host.click(roll, {kKeyboardWidth + noteW * 0.5, 100});
    check(std::fabs(kernel->positionSec() - demo::kSeconds * 0.5) < 0.2, "a click on the roll moves the playhead there");
    host.click(view->wave, {kKeyboardWidth + noteW * 0.25, 40});
    check(std::fabs(kernel->positionSec() - demo::kSeconds * 0.25) < 0.2, "a click on the waveform moves the playhead");
    const double fitPx = view->tl->pxPerSec;
    host.sendWheel(roll->toWindow({kKeyboardWidth + 100, 100}), 0, 3, kControl, false);
    check(!view->tl->isFit && view->tl->pxPerSec > fitPx, "Ctrl + wheel zooms in");
    const double y0 = view->tl->scrollY;
    host.sendWheel(roll->toWindow({kKeyboardWidth + 120, 100}), 0, -3, 0, false);
    check(view->tl->scrollY != y0, "the wheel scrolls the rows");
    const double rowH = view->tl->rowH;
    host.sendWheel(roll->toWindow({kKeyboardWidth + 120, 100}), 0, 3, kAlt, false);
    check(view->tl->rowH > rowH, "Alt + wheel makes the rows taller");
    view->zoomSlider->onChange(0.0);
    check(view->tl->isFit, "the zoom slider at its left end shows the whole song");

    std::printf("export tempo, mute input, record, clear\n");
    const double bpm = kernel->exportBpm();
    host.click(view->tempoStepper, {view->tempoStepper->frame().w - 10, 8});
    check(std::fabs(kernel->exportBpm() - (bpm + 1)) < 1e-9, "the stepper's up arrow raises the export tempo");
    host.sendWheel(view->tempoStepper->toWindow({20, 20}), 0, -1, 0, false);
    check(std::fabs(kernel->exportBpm() - bpm) < 1e-9, "the wheel on the stepper lowers it again");
    host.clickCentre(view->muteButton);
    check(kernel->param(kParamMuteInput) >= 0.5f, "MUTE silences the input");
    host.clickCentre(view->muteButton);
    check(kernel->param(kParamMuteInput) < 0.5f, "MUTE again lets it through");
    {
        const std::string midi = view->writeMidiToMusicFolder();
        const ParsedMidi parsed = parseMidiFile([&] {
            std::vector<uint8_t> bytes;
            if (std::FILE* f = openFile(midi, "rb")) {
                uint8_t b[4096];
                for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) bytes.insert(bytes.end(), b, b + n);
                std::fclose(f);
            }
            return bytes;
        }());
        check(!midi.empty() && parsed.valid && parsed.tracks == 6, "Drag MIDI out writes a valid file with one track per instrument to Music\\Tonetrace");
        if (!midi.empty()) removeFile(midi);
    }
    host.clickCentre(view->recordButton);
    check(kernel->param(kParamRecord) >= 0.5f && !kernel->isPlaying(), "the record button arms the recording and stops the playback");
    host.clickCentre(view->recordButton);
    check(kernel->param(kParamRecord) < 0.5f, "pressed again it stops");
    host.clickCentre(view->clearButton);
    view->refreshNow();
    check(!kernel->document() && !view->openButton->hidden() && view->stripByProgram.empty(), "the trash button removes the song: the drop zone is back");

    std::printf("diagnostics, About, banners\n");
    DiagnosticsPanel* diag = view->diag;
    check(diag->hidden(), "the diagnostics panel starts closed");
    host.clickCentre(view->optionsButton);
    check(!diag->hidden(), "the options button opens the diagnostics");
    const std::string report = diag->reportText();
    check(report.find(std::string("Tonetrace ") + TTR_VERSION_STRING) != std::string::npos && report.find("Transcription model") != std::string::npos,
          "the report names the version and the model status");
    host.clickCentre(view->optionsButton);
    check(diag->hidden(), "and closes it again");
    AboutPanel* about = view->about;
    view->logo->onClick();
    check(about->isShowing(), "the logo opens About");
    check(host.sendKey({Key::Escape, 0, 0}) && !about->isShowing(), "Escape closes About");
    Sleep(250);
    about->tick();
    check(about->hidden(), "and it fades out");
    kernel->notice("Test notice", NoticeLevel::Info);
    view->refreshNow();
    check(view->banner->isShowing() && view->banner->text() == "Test notice", "a kernel notice becomes a banner");
    host.click(view->banner, {view->banner->frame().w - 12, 20});
    check(!view->banner->isShowing(), "the banner's x closes it");

    std::printf("minimum size\n");
    host.resize(kMinimumWidth, kMinimumHeight);
    view->refreshNow();
    check(view->layoutProblems("empty 1024x640") == 0, "layout at the minimum size (empty)");
    view->importSong("C:\\demo\\Night Drive.wav");
    tk::waitFor([&] { return kernel->document() && kernel->document()->transcription.phase == TranscriptionPhase::Done; });
    view->refreshNow();
    check(view->layoutProblems("song 1024x640") == 0, "layout at the minimum size (song)");
    check(host.writePng(tmp, 2.0), "renders at 200 % display scale");
    removeFile(tmp);

    view->shutdown();
    kernel->deactivate();
    kernel->clearDocument();
    setTranscriber(nullptr);
    std::printf("%s\n", gFailures ? "UI INTERACTION TEST FAILED" : "UI INTERACTION TEST PASSED");
    return gFailures ? 1 : 0;
}
