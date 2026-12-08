// FNS Doctor - string, filesystem and time helpers
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fnsd {

// Paths ---------------------------------------------------------------------
namespace paths {
constexpr const char* CrashReports = "sdmc:/atmosphere/crash_reports";
constexpr const char* FatalErrors  = "sdmc:/atmosphere/fatal_errors";
constexpr const char* FatalReports = "sdmc:/atmosphere/fatal_reports";
constexpr const char* ErptReports  = "sdmc:/atmosphere/erpt_reports";
constexpr const char* Contents     = "sdmc:/atmosphere/contents";
constexpr const char* Overlays     = "sdmc:/switch/.overlays";
constexpr const char* AppRoot      = "sdmc:/switch/FNS-Doctor";
constexpr const char* Signatures   = "sdmc:/switch/FNS-Doctor/signatures.json";
constexpr const char* State        = "sdmc:/switch/FNS-Doctor/state.json";
constexpr const char* Archive      = "sdmc:/switch/FNS-Doctor/archive";
constexpr const char* Exports      = "sdmc:/switch/FNS-Doctor/exports";
constexpr const char* Quarantine   = "sdmc:/switch/FNS-Doctor/quarantine";
constexpr const char* QuarantineManifest = "sdmc:/switch/FNS-Doctor/quarantine/manifest.json";
}

// Strings -------------------------------------------------------------------
std::string strfmt(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string trim(const std::string& s);
std::string toLower(std::string s);
std::string toUpper(std::string s);
bool startsWith(const std::string& s, const std::string& prefix);
bool endsWith(const std::string& s, const std::string& suffix);
bool icontains(const std::string& hay, const std::string& needle);
bool iequals(const std::string& a, const std::string& b);
std::vector<std::string> split(const std::string& s, char sep);
std::vector<std::string> splitLines(const std::string& s);
std::string hex16(uint64_t v);
bool parseHexU64(const std::string& s, uint64_t& out);
std::string baseName(const std::string& path);
std::string parentDir(const std::string& path);
std::string joinPath(const std::string& a, const std::string& b);
std::string displayPath(const std::string& sdmcPath); // "sdmc:/x" -> "/x"
std::string replaceAll(std::string s, const std::string& from, const std::string& to);

// Filesystem ----------------------------------------------------------------
struct DirEntry {
    std::string name;
    bool isDir = false;
    uint64_t size = 0;
    int64_t mtime = 0;
};

bool readFile(const std::string& path, std::string& out, size_t maxBytes = 8u * 1024u * 1024u);
bool writeFile(const std::string& path, const std::string& data);
bool fileExists(const std::string& path);
bool dirExists(const std::string& path);
bool pathExists(const std::string& path);
bool mkdirs(const std::string& path);
std::vector<DirEntry> listDir(const std::string& path, bool withStat = true);
int64_t fileMTime(const std::string& path);
int64_t newestMTime(const std::string& path, int maxDepth = 2); // recursive newest mtime
bool movePath(const std::string& from, const std::string& to);
bool removeRecursive(const std::string& path);
uint64_t dirSize(const std::string& path, int maxDepth = 4);

// Time ----------------------------------------------------------------------
int64_t nowPosix();
std::string formatDateTime(int64_t posix, bool seconds = false); // dd/mm/yyyy hh:mm
std::string formatShortDateTime(int64_t posix);                   // dd/mm hh:mm
std::string formatStamp(int64_t posix);                           // yyyymmdd_hhmmss
std::string formatAgo(int64_t posix);                             // "ha 5 min"
std::string formatDuration(int64_t seconds);
std::string formatSize(uint64_t bytes);

} // namespace fnsd
