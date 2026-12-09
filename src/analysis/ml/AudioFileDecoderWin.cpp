// Windows audio file decoder for the song import: Media Foundation (mp3, m4a/aac/mp4, flac, compressed wav) plus small
// readers for PCM/float WAV and AIFF/AIFC (Media Foundation does not open AIFF). Output: 16 bit at the requested rate, one
// or two channels. Media Foundation is loaded at run time: Windows "N" editions ship without it, and the plug-in must
// still load there (WAV and AIFF keep working, the other formats report how to get the Media Feature Pack).
#include "analysis/ml/AudioFileDecoder.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include "analysis/ml/Resampler.h"
#include "core/Platform.h"

namespace ttr {

namespace {

template <class T>
struct Com {
    T* p = nullptr;
    ~Com() { if (p) p->Release(); }
    T** put() { if (p) { p->Release(); p = nullptr; } return &p; }
    T* operator->() const { return p; }
};

std::string hresultText(const char* what, HRESULT hr) {
    char text[128];
    std::snprintf(text, sizeof text, "%s (Media Foundation error 0x%08lX)", what, static_cast<unsigned long>(hr));
    return text;
}

int16_t toInt16(float v) { return int16_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f)); }

// The first one or two channels as float planes at `fromRate` -> 16 bit interleaved at `toRate` (planes are consumed).
void convertPlanes(std::vector<std::vector<float>>& planes, double fromRate, double toRate, size_t limitFrames, DecodedAudio* out) {
    const int kept = int(planes.size());
    for (auto& plane : planes)
        if (std::abs(fromRate - toRate) >= 0.5) plane = resampleMono(plane.data(), plane.size(), fromRate, toRate);
    size_t outFrames = planes.empty() ? 0 : planes[0].size();
    for (const auto& p : planes) outFrames = std::min(outFrames, p.size());
    if (outFrames > limitFrames) { outFrames = limitFrames; out->truncated = true; }
    out->samples.resize(outFrames * size_t(kept));
    for (int c = 0; c < kept; ++c) {
        for (size_t f = 0; f < outFrames; ++f) out->samples[f * size_t(kept) + size_t(c)] = toInt16(planes[size_t(c)][f]);
        std::vector<float>().swap(planes[size_t(c)]);
    }
    out->channels = kept;
    out->sampleRate = toRate;
}

// Collects interleaved float frames into the planes of the first one or two channels.
struct PlaneSink {
    explicit PlaneSink(int channels, size_t reserveFrames) : channels(channels), planes(static_cast<size_t>(std::min(channels, 2))) {
        for (auto& p : planes) p.reserve(reserveFrames);
    }
    void add(const float* frames, size_t count) {  // count frames
        for (size_t f = 0; f < count; ++f)
            for (size_t c = 0; c < planes.size(); ++c) planes[c].push_back(frames[f * size_t(channels) + c]);
    }
    size_t frames() const { return planes.empty() ? 0 : planes[0].size(); }
    int channels;
    std::vector<std::vector<float>> planes;
};

// ---- Media Foundation (mfplat.dll, mfreadwrite.dll: loaded on first use) ----

struct MfApi {
    HRESULT(WINAPI* startup)(ULONG, DWORD) = nullptr;
    HRESULT(WINAPI* shutdown)() = nullptr;
    HRESULT(WINAPI* createMediaType)(IMFMediaType**) = nullptr;
    HRESULT(WINAPI* createReader)(LPCWSTR, IMFAttributes*, IMFSourceReader**) = nullptr;
    bool ok() const { return startup && shutdown && createMediaType && createReader; }
};

const MfApi& mfApi() {
    static const MfApi api = [] {
        MfApi a;
        HMODULE plat = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        HMODULE rw = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (plat) {
            a.startup = reinterpret_cast<decltype(a.startup)>(reinterpret_cast<void*>(GetProcAddress(plat, "MFStartup")));
            a.shutdown = reinterpret_cast<decltype(a.shutdown)>(reinterpret_cast<void*>(GetProcAddress(plat, "MFShutdown")));
            a.createMediaType = reinterpret_cast<decltype(a.createMediaType)>(reinterpret_cast<void*>(GetProcAddress(plat, "MFCreateMediaType")));
        }
        if (rw) a.createReader = reinterpret_cast<decltype(a.createReader)>(reinterpret_cast<void*>(GetProcAddress(rw, "MFCreateSourceReaderFromURL")));
        return a;  // the DLLs stay loaded for the life of the process
    }();
    return api;
}

struct MfSession {
    bool ok = false;
    MfSession() {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        coInit_ = SUCCEEDED(co);  // S_FALSE counts too; RPC_E_CHANGED_MODE: COM is already up in another mode, fine
        ok = mfApi().ok() && SUCCEEDED(mfApi().startup(MF_VERSION, MFSTARTUP_LITE));
    }
    ~MfSession() {
        if (ok) mfApi().shutdown();
        if (coInit_) CoUninitialize();
    }

private:
    bool coInit_ = false;
};

bool decodeWithMediaFoundation(const std::string& path, double sampleRate, double maxSeconds, DecodedAudio* out, std::string* reason) {
    MfSession session;
    if (!session.ok) {
        *reason = "Windows Media Foundation is missing (Windows N: install the Media Feature Pack) - wav and aiff still work";
        return false;
    }
    Com<IMFSourceReader> reader;
    HRESULT hr = mfApi().createReader(widen(path).c_str(), nullptr, reader.put());
    if (FAILED(hr)) { *reason = hresultText("the file could not be opened", hr); return false; }
    const DWORD stream = DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    reader->SetStreamSelection(stream, TRUE);

    Com<IMFMediaType> native;
    hr = reader->GetNativeMediaType(stream, 0, native.put());
    if (FAILED(hr)) { *reason = hresultText("the file has no audio track", hr); return false; }
    UINT32 channels = 0, rate = 0;
    native->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
    native->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
    if (channels == 0 || channels > 64 || rate == 0) { *reason = "unsupported channel layout"; return false; }

    // Float at the file's own rate and channel count; Tonetrace's resampler does the rest.
    Com<IMFMediaType> wanted;
    if (FAILED(mfApi().createMediaType(wanted.put())) || !wanted.p) { *reason = "Media Foundation failed"; return false; }
    wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    wanted->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
    wanted->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels);
    wanted->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
    wanted->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
    wanted->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4 * channels);
    wanted->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 4 * channels * rate);
    hr = reader->SetCurrentMediaType(stream, nullptr, wanted.p);
    if (FAILED(hr)) { *reason = hresultText("cannot convert this audio format", hr); return false; }

    double fileSeconds = 0.0;
    PROPVARIANT duration;
    PropVariantInit(&duration);
    if (SUCCEEDED(reader->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &duration)) && duration.vt == VT_UI8)
        fileSeconds = double(duration.uhVal.QuadPart) / 1e7;
    PropVariantClear(&duration);

    const size_t limitIn = size_t(maxSeconds * rate) + 1;
    PlaneSink sink(int(channels), fileSeconds > 0.0 ? std::min(limitIn, size_t(fileSeconds * rate) + 1) : 0);
    bool cut = false;
    for (;;) {
        DWORD flags = 0;
        Com<IMFSample> sample;
        hr = reader->ReadSample(stream, 0, nullptr, &flags, nullptr, sample.put());
        if (FAILED(hr)) { *reason = hresultText("the file could not be decoded", hr); return false; }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
        if (!sample.p) continue;
        Com<IMFMediaBuffer> buffer;
        if (FAILED(sample->ConvertToContiguousBuffer(buffer.put()))) continue;
        BYTE* data = nullptr;
        DWORD bytes = 0;
        if (FAILED(buffer->Lock(&data, nullptr, &bytes))) continue;
        const size_t count = bytes / (sizeof(float) * channels);
        const size_t room = limitIn - std::min(limitIn, sink.frames());
        sink.add(reinterpret_cast<const float*>(data), std::min(count, room));
        buffer->Unlock();
        if (count > room) { cut = true; break; }
    }
    const size_t decoded = sink.frames();
    if (decoded == 0) { *reason = "the file contains no audio"; return false; }
    out->truncated = cut;
    convertPlanes(sink.planes, double(rate), sampleRate, size_t(maxSeconds * sampleRate), out);
    out->fileSeconds = fileSeconds > 0.0 ? fileSeconds : double(decoded) / rate;
    return true;
}

// ---- AIFF / AIFC (big-endian PCM, 'sowt' little-endian PCM, 32/64 bit float) ----

uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }

double extended80(const uint8_t* p) {  // IEEE 754 80-bit extended (the AIFF sample rate)
    const int exponent = ((p[0] & 0x7F) << 8 | p[1]) - 16383;
    uint64_t mantissa = 0;
    for (int i = 0; i < 8; ++i) mantissa = mantissa << 8 | p[2 + i];
    const double value = std::ldexp(double(mantissa), exponent - 63);
    return (p[0] & 0x80) ? -value : value;
}

bool decodeAiff(const std::string& path, double sampleRate, double maxSeconds, DecodedAudio* out, std::string* reason) {
    std::FILE* file = openFile(path, "rb");
    if (!file) { *reason = "the file could not be opened"; return false; }
    std::vector<uint8_t> bytes;
    {
        uint8_t block[1 << 16];
        for (size_t n; (n = std::fread(block, 1, sizeof block, file)) > 0;) bytes.insert(bytes.end(), block, block + n);
        std::fclose(file);
    }
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "FORM", 4) != 0 ||
        (std::memcmp(bytes.data() + 8, "AIFF", 4) != 0 && std::memcmp(bytes.data() + 8, "AIFC", 4) != 0)) {
        *reason = "not an AIFF file";
        return false;
    }
    int channels = 0, bits = 0;
    uint32_t frameCount = 0;
    double rate = 0.0;
    char compression[5] = "NONE";
    const uint8_t* sound = nullptr;
    size_t soundBytes = 0;
    for (size_t pos = 12; pos + 8 <= bytes.size();) {
        const uint8_t* chunk = bytes.data() + pos;
        const size_t size = be32(chunk + 4);
        const size_t avail = std::min(size, bytes.size() - pos - 8);
        if (std::memcmp(chunk, "COMM", 4) == 0 && avail >= 18) {
            channels = be16(chunk + 8);
            frameCount = be32(chunk + 10);
            bits = be16(chunk + 14);
            rate = extended80(chunk + 16);
            if (avail >= 22) std::memcpy(compression, chunk + 26, 4);
        } else if (std::memcmp(chunk, "SSND", 4) == 0 && avail >= 8) {
            const size_t offset = be32(chunk + 8);
            if (offset + 8 <= avail) { sound = chunk + 16 + offset; soundBytes = avail - 8 - offset; }
        }
        pos += 8 + size + (size & 1);
    }
    const bool isFloat = std::memcmp(compression, "fl32", 4) == 0 || std::memcmp(compression, "FL32", 4) == 0 || std::memcmp(compression, "fl64", 4) == 0;
    const bool isLittle = std::memcmp(compression, "sowt", 4) == 0;
    const bool isPcm = std::memcmp(compression, "NONE", 4) == 0 || std::memcmp(compression, "twos", 4) == 0 || isLittle;
    if (!sound || channels <= 0 || channels > 64 || !(rate > 0.0)) { *reason = "the AIFF file is damaged"; return false; }
    if (!isPcm && !isFloat) { *reason = "this AIFF compression is not supported"; return false; }
    const int sampleBytes = isFloat ? (compression[2] == '6' ? 8 : 4) : (bits + 7) / 8;
    if (sampleBytes < 1 || sampleBytes > 8) { *reason = "unsupported AIFF sample size"; return false; }
    const size_t frames = std::min<size_t>(frameCount, soundBytes / (size_t(sampleBytes) * size_t(channels)));
    const size_t keepFrames = std::min(frames, size_t(maxSeconds * rate) + 1);
    std::vector<std::vector<float>> planes(static_cast<size_t>(std::min(channels, 2)), std::vector<float>(keepFrames));
    for (size_t i = 0; i < keepFrames * size_t(channels); ++i) {
        if (i % size_t(channels) >= planes.size()) continue;  // channels after the second are dropped
        const uint8_t* s = sound + i * size_t(sampleBytes);
        float v = 0.0f;
        if (isFloat && sampleBytes == 4) {
            const uint32_t u = be32(s);
            std::memcpy(&v, &u, 4);
        } else if (isFloat) {
            const uint64_t u = uint64_t(be32(s)) << 32 | be32(s + 4);
            double d;
            std::memcpy(&d, &u, 8);
            v = float(d);
        } else {
            int64_t acc = 0;
            for (int b = 0; b < sampleBytes; ++b) acc = acc << 8 | (isLittle ? s[sampleBytes - 1 - b] : s[b]);
            acc <<= 64 - 8 * sampleBytes;  // sign-extend from the top
            v = float(double(acc) / 9223372036854775808.0);
        }
        planes[i % size_t(channels)][i / size_t(channels)] = std::isfinite(v) ? v : 0.0f;
    }
    bytes.clear();
    bytes.shrink_to_fit();
    if (keepFrames == 0) { *reason = "the file contains no audio"; return false; }
    convertPlanes(planes, rate, sampleRate, size_t(maxSeconds * sampleRate), out);
    out->truncated = out->truncated || keepFrames < frames;
    out->fileSeconds = double(frames) / rate;
    return true;
}

// ---- WAV / RF64-free RIFF: PCM 8/16/24/32 bit, IEEE float 32/64 bit, WAVE_FORMAT_EXTENSIBLE of those ----

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

// False (reason empty) when the file is a WAV this reader does not handle: Media Foundation gets it then.
bool decodeWav(const std::string& path, double sampleRate, double maxSeconds, DecodedAudio* out, std::string* reason) {
    std::FILE* file = openFile(path, "rb");
    if (!file) { *reason = "the file could not be opened"; return false; }
    std::vector<uint8_t> bytes;
    {
        uint8_t block[1 << 16];
        for (size_t n; (n = std::fread(block, 1, sizeof block, file)) > 0;) bytes.insert(bytes.end(), block, block + n);
        std::fclose(file);
    }
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) return false;
    int format = 0, channels = 0, bits = 0;
    double rate = 0.0;
    const uint8_t* data = nullptr;
    size_t dataBytes = 0;
    for (size_t pos = 12; pos + 8 <= bytes.size();) {
        const uint8_t* chunk = bytes.data() + pos;
        const size_t size = le32(chunk + 4);
        const size_t avail = std::min(size, bytes.size() - pos - 8);
        if (std::memcmp(chunk, "fmt ", 4) == 0 && avail >= 16) {
            format = le16(chunk + 8);
            channels = le16(chunk + 10);
            rate = le32(chunk + 12);
            bits = le16(chunk + 22);
            if (format == 0xFFFE && avail >= 40) format = le16(chunk + 32);  // WAVE_FORMAT_EXTENSIBLE: the sub-format's tag
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            data = chunk + 8;
            dataBytes = avail;  // also a truncated file: what is there
        }
        pos += 8 + size + (size & 1);
    }
    const bool isPcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool isFloat = format == 3 && (bits == 32 || bits == 64);
    if (!data || (!isPcm && !isFloat) || channels <= 0 || channels > 64 || !(rate > 0.0)) return false;
    const int sampleBytes = bits / 8;
    const size_t frames = dataBytes / (size_t(sampleBytes) * size_t(channels));
    const size_t keepFrames = std::min(frames, size_t(maxSeconds * rate) + 1);
    std::vector<std::vector<float>> planes(static_cast<size_t>(std::min(channels, 2)), std::vector<float>(keepFrames));
    for (size_t i = 0; i < keepFrames * size_t(channels); ++i) {
        if (i % size_t(channels) >= planes.size()) continue;  // channels after the second are dropped
        const uint8_t* p = data + i * size_t(sampleBytes);
        float v = 0.0f;
        if (isFloat && bits == 32) {
            const uint32_t u = le32(p);
            std::memcpy(&v, &u, 4);
        } else if (isFloat) {
            const uint64_t u = uint64_t(le32(p)) | uint64_t(le32(p + 4)) << 32;
            double d;
            std::memcpy(&d, &u, 8);
            v = float(d);
        } else if (bits == 8) {
            v = (float(p[0]) - 128.0f) / 128.0f;  // 8 bit WAV is unsigned
        } else {
            int64_t acc = 0;
            for (int b = sampleBytes - 1; b >= 0; --b) acc = acc << 8 | p[b];
            acc <<= 64 - bits;
            v = float(double(acc) / 9223372036854775808.0);
        }
        planes[i % size_t(channels)][i / size_t(channels)] = std::isfinite(v) ? v : 0.0f;
    }
    bytes.clear();
    bytes.shrink_to_fit();
    if (keepFrames == 0) { *reason = "the file contains no audio"; return false; }
    convertPlanes(planes, rate, sampleRate, size_t(maxSeconds * sampleRate), out);
    out->truncated = out->truncated || keepFrames < frames;
    out->fileSeconds = double(frames) / rate;
    return true;
}

bool isAiffPath(const std::string& path) {
    std::string ext = path.substr(path.find_last_of('.') == std::string::npos ? path.size() : path.find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return ext == "aif" || ext == "aiff" || ext == "aifc";
}

}  // namespace

bool decodeWithCoreAudio(const std::string& path, double sampleRate, double maxSeconds, DecodedAudio* out, std::string* reason) {
    out->truncated = false;
    if (isAiffPath(path)) return decodeAiff(path, sampleRate, maxSeconds, out, reason);
    std::string why;
    if (decodeWav(path, sampleRate, maxSeconds, out, &why)) return true;
    if (!why.empty()) { *reason = why; return false; }  // a WAV of ours that is damaged
    return decodeWithMediaFoundation(path, sampleRate, maxSeconds, out, reason);
}

void installAudioFileDecoder() {
    static std::once_flag once;
    std::call_once(once, [] { setAudioDecoder(decodeWithCoreAudio); });
}

}  // namespace ttr
