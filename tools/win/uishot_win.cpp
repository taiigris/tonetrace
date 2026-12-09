// Renders the Windows editor (real MainView, real kernel, the synthetic demo song through a fake model) into PNG files,
// like tools/uishot.mm on macOS: empty window, a song while it is transcribed and played, the finished song, the
// instrument picker, diagnostics, About and the minimum size. Usage: tonetrace_uishot <output-dir> [scale]
#include <windows.h>
#include <objbase.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "TestDemoSong.h"
#include "TestKernel.h"
#include "core/Platform.h"
#include "ui/win/MainView.h"

using namespace ttr;
using namespace ttr::win;

namespace {
void play(TonetraceKernel& k, double seconds) { tk::run(k, tk::silence(size_t(seconds * tk::kRate / tk::kBlock))); }
}  // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "docs";
    const double scale = argc > 2 ? std::atof(argv[2]) : 1.0;
    makeDirectories(dir);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int failures = 0;

    demo::installDecoder();
    auto model = std::make_shared<tk::FakeTranscriber>(demo::chunks(), true);
    setTranscriber(model);
    auto kernel = std::make_shared<TonetraceKernel>();
    kernel->prepare(tk::kRate, tk::kBlock);
    kernel->setHostTransport(120.0, 0.0);
    auto rootView = std::make_unique<MainView>(std::make_shared<DirectHostBridge>(kernel));
    MainView* view = rootView.get();
    Host host(std::move(rootView));
    host.resize(kDefaultWidth, kDefaultHeight);
    view->attached();
    view->refreshNow();
    auto shot = [&](const char* name) {
        const std::string path = joinPath(dir, name);
        const bool ok = host.writePng(path, scale);
        std::printf("%s %s\n", ok ? "wrote" : "FAILED", path.c_str());
        failures += ok ? 0 : 1;
    };
    shot("screenshot-empty.png");

    // A song while it is transcribed: three of seven chunks done, played up to the middle of what is known.
    view->importSong("C:\\demo\\Night Drive.wav");
    tk::waitFor([&] { return kernel->document() && kernel->document()->audio; });
    for (int i = 0; i < 3; ++i) model->release();
    tk::waitFor([&] { return model->chunksDone.load() == 3 && kernel->document()->notes.size() > 100; });
    kernel->setParam(kParamMix, 0.65f);
    kernel->play();
    play(*kernel, 9.4);
    view->refreshNow();
    const Point hover{view->roll->frame().w * 0.26, view->roll->frame().h * 0.47};
    view->roll->setHover(&hover);
    view->transientUntil = 0;
    view->refreshNow();
    shot("screenshot.png");

    // Done, the pad muted, the bass a little louder: the strips show their state.
    model->releaseAll();
    tk::waitFor([&] { return kernel->document()->transcription.phase == TranscriptionPhase::Done; });
    kernel->setInstrumentMix(88, {true, false, 0.8f});
    kernel->setInstrumentMix(33, {false, false, 0.95f});
    play(*kernel, 6.0);
    view->roll->setHover(nullptr);
    view->transientUntil = 0;
    view->refreshNow();
    shot("screenshot-done.png");
    kernel->pause();

    view->picker->showWithSelection({26, 29, 33, 52, kDrumProgram}, false);
    view->refreshNow();
    shot("screenshot-instruments.png");
    view->picker->dismiss();

    kernel->diagnostics().setHost("Ableton Live 12.4.7");
    kernel->setChannels(2);
    view->toggleDiagnostics();
    view->refreshNow();
    shot("screenshot-diagnostics.png");
    view->toggleDiagnostics();

    view->showAbout();
    Sleep(250);
    view->about->tick();
    view->refreshNow();
    shot("screenshot-about.png");
    view->about->dismiss();
    Sleep(250);
    view->about->tick();

    host.resize(kMinimumWidth, kMinimumHeight);
    view->refreshNow();
    shot("screenshot-min.png");

    const DocumentPtr doc = kernel->document();
    std::printf("%zu notes, %zu instruments shown\n", doc ? doc->notes.size() : size_t(0), view->stripByProgram.size());
    view->shutdown();
    kernel->deactivate();
    kernel->clearDocument();
    setTranscriber(nullptr);
    std::printf("%s\n", failures ? "FAILED to write some images" : "screenshots written");
    return failures ? 1 : 0;
}
