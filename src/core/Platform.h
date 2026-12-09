// The few places where macOS and Windows differ for the platform-neutral core: folders, UTF-8 file names and paths.
// Paths are UTF-8 std::string everywhere; on Windows they are converted to UTF-16 only at the file API.
#pragma once
#include <cstdio>
#include <string>

namespace ttr {

#ifdef _WIN32
constexpr char kPathSeparator = '\\';
#else
constexpr char kPathSeparator = '/';
#endif

// Tonetrace's own data (models, model choice): ~/Library/Tonetrace on macOS, %LOCALAPPDATA%\Tonetrace on Windows.
std::string appDataFolder();
// The default log folder: ~/Library/Logs/Tonetrace on macOS, %LOCALAPPDATA%\Tonetrace\Logs on Windows.
std::string defaultLogFolder();
// Where exported MIDI files go: ~/Music/Tonetrace (macOS), the Music library\Tonetrace (Windows).
std::string midiExportFolder();
// a + separator + b.
std::string joinPath(const std::string& a, const std::string& b);
// Creates every missing folder of `path`. False when one cannot be created.
bool makeDirectories(const std::string& path);
bool fileExists(const std::string& path);
long long fileSize(const std::string& path);  // -1 when missing
bool removeFile(const std::string& path);
bool renameFile(const std::string& from, const std::string& to);  // replaces `to`
// fopen with a UTF-8 path.
std::FILE* openFile(const std::string& path, const char* mode);
// Position of the last path separator ('/' on macOS, '/' or '\' on Windows), npos when there is none.
size_t lastSeparator(const std::string& path);

#ifdef _WIN32
std::wstring widen(const std::string& utf8);
std::string narrow(const std::wstring& utf16);
#endif

}  // namespace ttr
