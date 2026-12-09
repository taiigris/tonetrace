#include "core/Logger.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <ctime>

#include "core/Platform.h"

namespace ttr {

namespace {

constexpr size_t kMaxLineBytes = 2048;
constexpr size_t kMaxWriterIds = 64;

std::string timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    const int millis = int(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
    tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    char text[48];
    const size_t n = strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%S", &local);
    snprintf(text + n, sizeof text - n, ".%03d", millis);
    return text;
}

const char* levelName(LogLevel l) { return l == LogLevel::Info ? "INFO " : l == LogLevel::Warn ? "WARN " : "ERROR"; }

}  // namespace

Logger& Logger::instance() {
    static Logger* logger = new Logger;  // never destroyed: kernels may still log while the process unloads the plug-in
    return *logger;
}

void Logger::configure(const std::string& directory, size_t maxBytes, int files) {
    std::lock_guard<std::mutex> lock(mutex_);
    closeLocked();
    dir_ = directory;
    maxBytes_ = std::max<size_t>(256, maxBytes);
    files_ = std::max(1, files);
    failed_ = false;
    writers_.clear();
}

std::string Logger::directory() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return dir_.empty() ? defaultLogFolder() : dir_;
}

std::string Logger::logPath() const { return joinPath(directory(), "Tonetrace.log"); }

std::vector<std::thread::id> Logger::writerThreads() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return writers_;
}

void Logger::closeLocked() {
    if (file_) std::fclose(file_);
    file_ = nullptr;
    size_ = 0;
}

bool Logger::openLocked() {
    if (file_) return true;
    if (failed_) return false;
    const std::string dir = dir_.empty() ? defaultLogFolder() : dir_;
    if (!makeDirectories(dir)) { failed_ = true; return false; }
    const std::string path = joinPath(dir, "Tonetrace.log");
    file_ = openFile(path, "ab");
    if (!file_) { failed_ = true; return false; }
    const long long bytes = fileSize(path);
    size_ = bytes > 0 ? size_t(bytes) : 0;
    return true;
}

// Tonetrace.log -> Tonetrace.1.log -> Tonetrace.2.log ...; the oldest one is dropped.
void Logger::rotateLocked() {
    closeLocked();
    const std::string dir = dir_.empty() ? defaultLogFolder() : dir_;
    auto name = [&](int i) { return joinPath(dir, i == 0 ? "Tonetrace.log" : "Tonetrace." + std::to_string(i) + ".log"); };
    removeFile(name(files_ - 1));
    for (int i = files_ - 2; i >= 0; --i) renameFile(name(i), name(i + 1));
}

void Logger::log(LogLevel level, int instanceId, const std::string& message) {
    std::string line = timestamp() + " [#" + std::to_string(instanceId) + "] " + levelName(level) + " " + message;
    if (line.size() > kMaxLineBytes) line.resize(kMaxLineBytes);
    line.push_back('\n');
    std::lock_guard<std::mutex> lock(mutex_);
    const std::thread::id me = std::this_thread::get_id();
    if (writers_.size() < kMaxWriterIds && std::find(writers_.begin(), writers_.end(), me) == writers_.end()) writers_.push_back(me);
    if (!openLocked()) return;
    if (size_ > 0 && size_ + line.size() > maxBytes_) {
        rotateLocked();
        if (!openLocked()) return;
    }
    const size_t written = std::fwrite(line.data(), 1, line.size(), file_);
    std::fflush(file_);
    size_ += written;
}

int nextInstanceId() {
    static std::atomic<int> counter{0};
    return ++counter;
}

namespace {
void logv(LogLevel level, int instanceId, const char* fmt, va_list args) {
    char text[kMaxLineBytes];
    vsnprintf(text, sizeof text, fmt, args);
    Logger::instance().log(level, instanceId, text);
}
}  // namespace

void logInfo(int id, const char* fmt, ...) { va_list a; va_start(a, fmt); logv(LogLevel::Info, id, fmt, a); va_end(a); }
void logWarn(int id, const char* fmt, ...) { va_list a; va_start(a, fmt); logv(LogLevel::Warn, id, fmt, a); va_end(a); }
void logError(int id, const char* fmt, ...) { va_list a; va_start(a, fmt); logv(LogLevel::Error, id, fmt, a); va_end(a); }

}  // namespace ttr
