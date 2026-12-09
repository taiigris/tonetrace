// Loading a whole song from a file (NeuralNote-style "drop a file" instead of recording it). The core only knows the
// decoder interface; the macOS implementation (ExtAudioFile: wav, aiff, mp3, m4a, flac, caf) registers itself from
// tonetrace_ml, tests register a fake.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ttr {

constexpr double kMaxSongSeconds = 600.0;    // longer files are cut here (the rest is ignored, with a notice)
constexpr double kSongDecodeRate = 44100.0;  // the player's audio; the model gets its own 16 kHz copy

struct DecodedAudio {
    std::vector<int16_t> samples;  // 16 bit, interleaved, `channels` per frame (1 or 2: further channels are dropped)
    int channels = 0;
    double sampleRate = 0.0;
    double fileSeconds = 0.0;  // length of the whole file (more than mono covers when it was cut)
    bool truncated = false;
};

// The formats in words, for messages and the drop zone.
#ifdef _WIN32
constexpr const char* kSongFormatsText = "wav, aiff, mp3, m4a or flac";
#else
constexpr const char* kSongFormatsText = "wav, aiff, mp3, m4a, flac or caf";
#endif

// Reads at most `maxSeconds` of `path` at `sampleRate` (mono or stereo). False with a readable reason on failure.
using AudioDecoder = std::function<bool(const std::string& path, double sampleRate, double maxSeconds, DecodedAudio* out, std::string* reason)>;

void setAudioDecoder(AudioDecoder decoder);
bool decodeAudioFile(const std::string& path, DecodedAudio* out, std::string* reason);

// File extensions the import accepts (lower case, without the dot).
const std::vector<std::string>& songFileExtensions();
bool isSongFile(const std::string& path);
// "My Song.mp3" for "/Volumes/Music/My Song.mp3" (and "C:\\Music\\My Song.mp3" on Windows).
std::string fileNameOf(const std::string& path);

}  // namespace ttr
