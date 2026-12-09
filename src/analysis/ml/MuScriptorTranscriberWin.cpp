// MuScriptor for the Windows plug-in: the same model files, choice and loader as MuScriptorTranscriber.mm (macOS), with
// the download over WinHTTP and the SHA256 check over CNG (bcrypt). Files live in %LOCALAPPDATA%\Tonetrace.
#include "analysis/ml/MuScriptorTranscriber.h"

#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <vector>

#include "analysis/ml/muscriptor/MuScriptorBridge.h"
#include "core/Logger.h"
#include "core/Platform.h"

namespace ttr {

namespace {

constexpr size_t kHashChunk = 8u << 20;  // 8 MB per read while hashing
constexpr const wchar_t* kModelHost = L"huggingface.co";
constexpr const char* kModelPath = "/DamRsn/muscriptor-gguf/resolve/main/v1/";

constexpr ModelFile kModelFiles[kNumModelSizes] = {
    {"muscriptor-small-f16.gguf", "925f55af65a20ebc4f8b45ceaf095a12b72493d436cb112623cd0041a1af23d4", 209425152},
    {"muscriptor-medium-f16.gguf", "3850cc9e5b436b17a09bd25b8f2615cb3366ab96a71e7b50f73a793a917fdf03", 618442496},
    {"muscriptor-large-f16.gguf", "35a750fb1ab1e77195cdc2c0b9b4aeea2f4d59f11f729f02af9920c4854ef72e", 2739142176},
};

// Download state per model size, shared between the worker thread (loader) and the download thread.
struct Download {
    std::mutex mutex;
    bool running = false;
    std::atomic<long long> received{0};
    long long total = 0;
    std::string error;  // last failure, cleared when a new download starts
};

Download& download(ModelSize size) {
    static std::array<Download, kNumModelSizes> downloads;
    return downloads[size_t(size)];
}

std::string choiceFile() { return joinPath(appDataFolder(), "model-size"); }

void storeChoice(ModelSize size) {
    makeDirectories(appDataFolder());
    if (std::FILE* f = openFile(choiceFile(), "wb")) {
        std::fprintf(f, "%s\n", modelSizeInfo(size).id);
        std::fclose(f);
    }
}

bool readChoice(ModelSize* size) {
    std::FILE* f = openFile(choiceFile(), "rb");
    if (!f) return false;
    char id[32] = {};
    const bool ok = std::fscanf(f, "%31s", id) == 1;
    std::fclose(f);
    return ok && parseModelSize(id, size);
}

std::string sha256Of(const std::string& path) {
    std::FILE* f = openFile(path, "rb");
    if (!f) return {};
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        std::vector<unsigned char> buffer(kHashChunk);
        for (size_t n; (n = std::fread(buffer.data(), 1, buffer.size(), f)) > 0;) BCryptHashData(hash, buffer.data(), ULONG(n), 0);
        unsigned char digest[32];
        if (BCryptFinishHash(hash, digest, sizeof digest, 0) == 0) {
            char byte[3];
            for (unsigned char b : digest) { std::snprintf(byte, sizeof byte, "%02x", b); hex += byte; }
        }
    }
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    std::fclose(f);
    return hex;
}

std::string lastErrorText(const char* what) {
    return std::string(what) + " (error " + std::to_string(unsigned(GetLastError())) + ")";
}

struct HttpHandle {
    HINTERNET h = nullptr;
    ~HttpHandle() { if (h) WinHttpCloseHandle(h); }
};

// Fetches the file into `part`, following Hugging Face's redirect to its CDN. Returns the error, empty on success.
std::string fetch(const ModelFile& file, const std::string& part, Download& state) {
    HttpHandle session, connect, request;
    session.h = WinHttpOpen(L"Tonetrace", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) session.h = WinHttpOpen(L"Tonetrace", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) return lastErrorText("download failed: no internet access");
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(session.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof redirect);
    WinHttpSetTimeouts(session.h, 30000, 30000, 30000, 60000);
    connect.h = WinHttpConnect(session.h, kModelHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect.h) return lastErrorText("download failed: cannot reach huggingface.co");
    const std::wstring object = widen(std::string(kModelPath) + file.name);
    request.h = WinHttpOpenRequest(connect.h, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request.h) return lastErrorText("download failed");
    if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.h, nullptr))
        return lastErrorText("download failed: no connection to huggingface.co");
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status != 200) return "download failed (HTTP " + std::to_string(unsigned(status)) + ")";
    std::FILE* out = openFile(part, "wb");
    if (!out) return "cannot store the download in " + part;
    std::vector<char> buffer(1 << 20);
    std::string failure;
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(request.h, buffer.data(), DWORD(buffer.size()), &got)) { failure = lastErrorText("download interrupted"); break; }
        if (got == 0) break;
        if (std::fwrite(buffer.data(), 1, got, out) != got) { failure = "cannot store the download (disk full?)"; break; }
        state.received.fetch_add(got);
    }
    std::fclose(out);
    return failure;
}

// Moves a finished download into place after the size and checksum match; returns the error otherwise.
std::string verifyAndInstall(const std::string& part, const std::string& target, const ModelFile& file) {
    if (fileSize(part) != file.bytes || sha256Of(part) != file.sha256) {
        removeFile(part);
        return "the downloaded model is damaged (checksum mismatch)";
    }
    if (!renameFile(part, target)) return lastErrorText("cannot store the model");
    return {};
}

struct DownloadJob {
    ModelSize size;
    std::string target;
    HMODULE module;
};

DWORD WINAPI runDownload(void* arg) {
    DownloadJob* job = static_cast<DownloadJob*>(arg);
    {
        const ModelFile& file = modelFile(job->size);
        Download& state = download(job->size);
        const std::string part = job->target + ".part";
        std::string failure = fetch(file, part, state);
        if (failure.empty()) failure = verifyAndInstall(part, job->target, file);
        else removeFile(part);
        std::lock_guard<std::mutex> lock(state.mutex);
        state.error = failure;
        state.running = false;
    }
    const HMODULE module = job->module;
    delete job;
    if (module) FreeLibraryAndExitThread(module, 0);
    return 0;
}

void startDownload(ModelSize size);

// Starts the download of one size unless it is running. Thread-safe, non-blocking.
void startDownload(ModelSize size) {
    Download& d = download(size);
    std::lock_guard<std::mutex> guard(d.mutex);
    if (d.running) return;
    const std::string target = muscriptorModelPath(size);
    const std::string dir = target.substr(0, lastSeparator(target));
    if (!makeDirectories(dir)) {
        d.error = "cannot create " + dir;
        return;
    }
    d.error.clear();
    d.running = true;
    d.received.store(0);
    d.total = modelFile(size).bytes;
    // The thread pins the plug-in DLL until it is done (a host may unload the plug-in while a model downloads) and
    // releases it with FreeLibraryAndExitThread, the one safe way for a thread to unload the module it runs in.
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&startDownload), &self);
    auto* job = new DownloadJob{size, target, self};
    HANDLE thread = CreateThread(nullptr, 0, &runDownload, job, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    } else {
        delete job;
        if (self) FreeLibrary(self);
        d.running = false;
        d.error = lastErrorText("cannot start the download");
    }
}

// Why the model is not on disk yet (progress or last error); starts the download when nothing is running.
std::string pendingReason(ModelSize size) {
    startDownload(size);
    Download& d = download(size);
    std::lock_guard<std::mutex> guard(d.mutex);
    if (d.running) {
        const double share = d.total > 0 ? std::min(1.0, double(d.received.load()) / double(d.total)) : 0.0;
        return "model downloading (" + std::to_string(int(share * 100.0)) + " % of " + modelSizeInfo(size).downloadText + ")";
    }
    return d.error.empty() ? "model not downloaded yet" : d.error;
}

class MuScriptorTranscriber final : public NoteTranscriber {
public:
    explicit MuScriptorTranscriber(std::shared_ptr<msb::Model> model) : model_(std::move(model)) {}
    bool transcribe(const std::vector<float>& audio, const std::vector<int>& programs, const ChunkCallback& onChunk, TaskControl* control,
                    std::string* reason) override {
        std::lock_guard<std::mutex> guard(mutex_);  // one transcription at a time per model (KV cache)
        std::vector<msb::Note> all;
        const auto cancel = [control] { return control && control->cancelled(); };
        TranscriptionChunk chunk;
        const msb::UpdateCallback onUpdate = [&](float progress, double finalizedSec, const std::vector<msb::Note>& fresh) {
            chunk.newNotes.clear();
            for (const msb::Note& n : fresh) chunk.newNotes.push_back({n.onset, n.offset, n.pitch, n.isDrum, n.program});
            chunk.finalizedSec = finalizedSec;
            chunk.progress = progress;
            if (onChunk) onChunk(chunk);
        };
        return msb::transcribe(*model_, audio.data(), audio.size(), programs, &all, cancel, onUpdate, reason);
    }

private:
    std::mutex mutex_;
    std::shared_ptr<msb::Model> model_;
};

std::shared_ptr<NoteTranscriber> loadTranscriber(std::string* reason) {
    std::string why;
    const ModelSize size = modelSize();
    const std::string path = muscriptorModelPath();
    const bool isOverride = std::getenv(kMuScriptorModelEnv) != nullptr;
    if (!fileExists(path)) {
        if (reason) *reason = isOverride ? "model not found: " + path : pendingReason(size);
        return nullptr;
    }
    std::shared_ptr<msb::Model> model = msb::load(path, &why);
    if (!model) {
        if (reason) *reason = why;
        logError(0, "transcription model %s could not be loaded: %s", modelSizeInfo(size).id, why.c_str());
        return nullptr;
    }
    // GPU (Vulkan) or CPU: the one fact that decides how fast a song is transcribed.
    logInfo(0, "transcription model %s loaded on %s", modelSizeInfo(size).id, msb::deviceName(*model).c_str());
    return std::make_shared<MuScriptorTranscriber>(std::move(model));
}

}  // namespace

const ModelFile& modelFile(ModelSize size) { return kModelFiles[std::clamp(int(size), 0, kNumModelSizes - 1)]; }

std::string muscriptorModelPath(ModelSize size) { return joinPath(joinPath(appDataFolder(), "models"), modelFile(size).name); }

std::string muscriptorModelPath() {
    if (const char* env = std::getenv(kMuScriptorModelEnv); env && *env) return env;
    return muscriptorModelPath(modelSize());
}

void installMuScriptorLoader() {
    static std::once_flag once;
    std::call_once(once, [] {
        ModelSize saved = kDefaultModelSize;
        if (readChoice(&saved)) setModelSize(saved);  // before the store hook: restoring is not a new choice
        setModelSizeStore(storeChoice);
        setModelAvailability([](ModelSize size) { return fileExists(muscriptorModelPath(size)); });
        setTranscriberLoader([](std::string* reason) { return loadTranscriber(reason); });
        setTranscriberPrefetch([]() -> std::string {
            if (std::getenv(kMuScriptorModelEnv) || fileExists(muscriptorModelPath())) return {};
            const ModelSize size = modelSize();
            startDownload(size);
            return std::string("Downloading the ") + modelSizeInfo(size).label + " transcription model (" + modelSizeInfo(size).downloadText +
                   ") once - songs are transcribed as soon as it is ready";
        });
    });
}

}  // namespace ttr
