#include "core/Platform.h"

#include <cerrno>
#include <cstdlib>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>
#else
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ttr {

#ifdef _WIN32

std::wstring widen(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), out.data(), n);
    return out;
}

std::string narrow(const std::wstring& utf16) {
    if (utf16.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, utf16.data(), int(utf16.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, utf16.data(), int(utf16.size()), out.data(), n, nullptr, nullptr);
    return out;
}

namespace {
std::string knownFolder(REFKNOWNFOLDERID id, const char* fallbackEnv) {
    PWSTR path = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &path)) && path) out = narrow(path);
    CoTaskMemFree(path);
    if (out.empty())
        if (const char* env = std::getenv(fallbackEnv)) out = env;
    return out.empty() ? std::string("C:\\Tonetrace") : out;
}
}  // namespace

std::string appDataFolder() { return knownFolder(FOLDERID_LocalAppData, "LOCALAPPDATA") + "\\Tonetrace"; }
std::string defaultLogFolder() { return appDataFolder() + "\\Logs"; }
std::string midiExportFolder() { return knownFolder(FOLDERID_Music, "USERPROFILE") + "\\Tonetrace"; }

bool makeDirectories(const std::string& path) {
    const std::wstring w = widen(path);
    for (size_t pos = 0; pos <= w.size(); ++pos) {
        if (pos != w.size() && w[pos] != L'\\' && w[pos] != L'/') continue;
        const std::wstring part = w.substr(0, pos);
        if (part.empty() || (part.size() == 2 && part[1] == L':') || part == L"\\" || part == L"\\\\") continue;  // root, drive
        if (!CreateDirectoryW(part.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
            if (pos > 2 && w[0] == L'\\' && w[1] == L'\\') continue;  // \\server\share parts cannot be created
            return false;
        }
    }
    return true;
}

bool fileExists(const std::string& path) {
    const DWORD a = GetFileAttributesW(widen(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

long long fileSize(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(widen(path).c_str(), GetFileExInfoStandard, &data)) return -1;
    return (static_cast<long long>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

bool removeFile(const std::string& path) { return DeleteFileW(widen(path).c_str()) != 0; }

bool renameFile(const std::string& from, const std::string& to) {
    return MoveFileExW(widen(from).c_str(), widen(to).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != 0;
}

std::FILE* openFile(const std::string& path, const char* mode) { return _wfopen(widen(path).c_str(), widen(mode).c_str()); }

size_t lastSeparator(const std::string& path) { return path.find_last_of("/\\"); }

#else

namespace {
std::string homeDirectory() {
    if (const char* home = std::getenv("HOME"))
        if (*home) return home;
    if (const passwd* pw = getpwuid(getuid())) return pw->pw_dir;
    return "/tmp";
}
}  // namespace

std::string appDataFolder() { return homeDirectory() + "/Library/Tonetrace"; }
std::string defaultLogFolder() { return homeDirectory() + "/Library/Logs/Tonetrace"; }
std::string midiExportFolder() { return homeDirectory() + "/Music/Tonetrace"; }

bool makeDirectories(const std::string& path) {
    for (size_t pos = 1; pos <= path.size(); ++pos) {
        if (pos != path.size() && path[pos] != '/') continue;
        const std::string part = path.substr(0, pos);
        if (mkdir(part.c_str(), 0755) != 0 && errno != EEXIST) return false;
    }
    return true;
}

bool fileExists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

long long fileSize(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 ? static_cast<long long>(st.st_size) : -1;
}

bool removeFile(const std::string& path) { return unlink(path.c_str()) == 0; }
bool renameFile(const std::string& from, const std::string& to) { return std::rename(from.c_str(), to.c_str()) == 0; }
std::FILE* openFile(const std::string& path, const char* mode) { return std::fopen(path.c_str(), mode); }
size_t lastSeparator(const std::string& path) { return path.find_last_of('/'); }

#endif

std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    const char last = a.back();
    if (last == '/' || last == kPathSeparator) return a + b;
    return a + kPathSeparator + b;
}

}  // namespace ttr
