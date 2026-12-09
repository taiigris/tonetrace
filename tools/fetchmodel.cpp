// Downloads a transcription model the way the plug-in does (same URL, checksum and folder) and waits until it is ready.
//   tonetrace_fetchmodel [small|medium|large]      prints FETCH OK / FETCH FAILED
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "analysis/ml/MuScriptorEngine.h"
#include "analysis/ml/MuScriptorTranscriber.h"

using namespace ttr;

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    installMuScriptorLoader();
    ModelSize size = modelSize();
    if (argc > 1 && !parseModelSize(argv[1], &size)) { std::printf("usage: tonetrace_fetchmodel [small|medium|large]\n"); return 2; }
    const ModelSize saved = modelSize();
    setModelSize(size);
    std::printf("%s model -> %s\n", modelSizeInfo(size).label, muscriptorModelPath(size).c_str());
    std::string last;
    for (;;) {
        std::string why;
        if (noteTranscriber(&why)) break;
        if (why != last) { std::printf("  %s\n", why.c_str()); last = why; }
        if (why.find("downloading") == std::string::npos && why != "model not downloaded yet") {
            std::printf("FETCH FAILED\n");
            setModelSize(saved);
            return 1;
        }
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    setModelSize(saved);
    std::printf("FETCH OK\n");
    return 0;
}
