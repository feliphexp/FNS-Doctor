#include "fnsd/util.hpp"

#include <cctype>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace fnsd {

// ---------------------------------------------------------------------------
// Strings
// ---------------------------------------------------------------------------
std::string strfmt(const char* fmt, ...) {
    char stackBuf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(stackBuf, sizeof(stackBuf), fmt, ap);
    va_end(ap);
    if (n < 0) return {};
    if ((size_t)n < sizeof(stackBuf)) return std::string(stackBuf, (size_t)n);
    std::string out((size_t)n + 1, '\0');
    va_start(ap, fmt);
    vsnprintf(&out[0], out.size(), fmt, ap);
    va_end(ap);
    out.resize((size_t)n);
    return out;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

std::string toLower(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

std::string toUpper(std::string s) {
    for (auto& c : s) c = (char)toupper((unsigned char)c);
    return s;
}

bool startsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool icontains(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    if (needle.size() > hay.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        size_t j = 0;
        while (j < needle.size() && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) ++j;
        if (j == needle.size()) return true;
    }
    return false;
}

bool iequals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == sep) {
            out.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    }
    return out;
}

std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\n') {
            size_t end = i;
            if (end > start && s[end - 1] == '\r') --end;
            out.push_back(s.substr(start, end - start));
            start = i + 1;
        }
    }
    if (start < s.size()) {
        std::string last = s.substr(start);
        if (!last.empty() && last.back() == '\r') last.pop_back();
        out.push_back(last);
    }
    return out;
}

std::string hex16(uint64_t v) {
    return strfmt("%016lX", (unsigned long)v);
}

bool parseHexU64(const std::string& sIn, uint64_t& out) {
    std::string s = trim(sIn);
    if (startsWith(s, "0x") || startsWith(s, "0X")) s = s.substr(2);
    if (s.empty() || s.size() > 16) return false;
    uint64_t v = 0;
    for (char c : s) {
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (uint64_t)(c - 'A' + 10);
        else return false;
    }
    out = v;
    return true;
}

std::string baseName(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    return p == std::string::npos ? path : path.substr(p + 1);
}

std::string parentDir(const std::string& path) {
    size_t p = path.find_last_of('/');
    if (p == std::string::npos) return "";
    return path.substr(0, p);
}

std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (a.back() == '/') return a + b;
    return a + "/" + b;
}

std::string displayPath(const std::string& p) {
    if (startsWith(p, "sdmc:")) return p.substr(5);
    return p;
}

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

// ---------------------------------------------------------------------------
// Filesystem
// ---------------------------------------------------------------------------
bool readFile(const std::string& path, std::string& out, size_t maxBytes) {
    out.clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len < 0) { fclose(f); return false; }
    size_t toRead = (size_t)len;
    if (toRead > maxBytes) toRead = maxBytes;
    out.resize(toRead);
    size_t got = toRead ? fread(&out[0], 1, toRead, f) : 0;
    out.resize(got);
    fclose(f);
    return true;
}

bool writeFile(const std::string& path, const std::string& data) {
    mkdirs(parentDir(path));
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    size_t w = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
    fclose(f);
    if (w != data.size()) { remove(tmp.c_str()); return false; }
    remove(path.c_str());
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        // Fallback: write directly
        f = fopen(path.c_str(), "wb");
        if (!f) return false;
        w = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
        fclose(f);
        remove(tmp.c_str());
        return w == data.size();
    }
    return true;
}

bool fileExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool dirExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool pathExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool mkdirs(const std::string& path) {
    if (path.empty()) return false;
    if (dirExists(path)) return true;
    size_t start = path.find(":/");
    start = (start == std::string::npos) ? 1 : start + 2;
    for (size_t i = start; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/') {
            std::string sub = path.substr(0, i);
            if (!sub.empty() && !dirExists(sub)) mkdir(sub.c_str(), 0777);
        }
    }
    return dirExists(path);
}

std::vector<DirEntry> listDir(const std::string& path, bool withStat) {
    std::vector<DirEntry> out;
    DIR* d = opendir(path.c_str());
    if (!d) return out;
    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        DirEntry e;
        e.name = ent->d_name;
        e.isDir = ent->d_type == DT_DIR;
        if (withStat) {
            struct stat st;
            std::string full = joinPath(path, e.name);
            if (stat(full.c_str(), &st) == 0) {
                e.isDir = S_ISDIR(st.st_mode);
                e.size = (uint64_t)st.st_size;
                e.mtime = (int64_t)st.st_mtime;
            }
        }
        out.push_back(e);
    }
    closedir(d);
    return out;
}

int64_t fileMTime(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return (int64_t)st.st_mtime;
}

int64_t newestMTime(const std::string& path, int maxDepth) {
    int64_t best = fileMTime(path);
    if (maxDepth <= 0 || !dirExists(path)) return best;
    for (const auto& e : listDir(path)) {
        int64_t t = e.isDir ? newestMTime(joinPath(path, e.name), maxDepth - 1) : e.mtime;
        if (t > best) best = t;
    }
    return best;
}

bool movePath(const std::string& from, const std::string& to) {
    mkdirs(parentDir(to));
    return rename(from.c_str(), to.c_str()) == 0;
}

bool removeRecursive(const std::string& path) {
    if (dirExists(path)) {
        for (const auto& e : listDir(path, false)) {
            removeRecursive(joinPath(path, e.name));
        }
        return rmdir(path.c_str()) == 0;
    }
    return remove(path.c_str()) == 0;
}

uint64_t dirSize(const std::string& path, int maxDepth) {
    uint64_t total = 0;
    for (const auto& e : listDir(path)) {
        if (e.isDir) {
            if (maxDepth > 0) total += dirSize(joinPath(path, e.name), maxDepth - 1);
        } else {
            total += e.size;
        }
    }
    return total;
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
int64_t nowPosix() {
#ifdef __SWITCH__
    u64 ts = 0;
    if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &ts))) return (int64_t)ts;
#endif
    return (int64_t)time(nullptr);
}

namespace {
struct Cal { int y, mo, d, h, mi, s; };

Cal toCal(int64_t posix) {
    Cal c{1970, 1, 1, 0, 0, 0};
#ifdef __SWITCH__
    TimeCalendarTime ct{};
    TimeCalendarAdditionalInfo info{};
    if (R_SUCCEEDED(timeToCalendarTimeWithMyRule((u64)posix, &ct, &info))) {
        c.y = ct.year; c.mo = ct.month; c.d = ct.day; c.h = ct.hour; c.mi = ct.minute; c.s = ct.second;
        return c;
    }
#endif
    time_t t = (time_t)posix;
    struct tm tmv;
    if (gmtime_r(&t, &tmv)) {
        c.y = tmv.tm_year + 1900; c.mo = tmv.tm_mon + 1; c.d = tmv.tm_mday;
        c.h = tmv.tm_hour; c.mi = tmv.tm_min; c.s = tmv.tm_sec;
    }
    return c;
}
} // namespace

std::string formatDateTime(int64_t posix, bool seconds) {
    if (posix <= 0) return "Data desconhecida";
    Cal c = toCal(posix);
    if (seconds) return strfmt("%02d/%02d/%04d %02d:%02d:%02d", c.d, c.mo, c.y, c.h, c.mi, c.s);
    return strfmt("%02d/%02d/%04d %02d:%02d", c.d, c.mo, c.y, c.h, c.mi);
}

std::string formatShortDateTime(int64_t posix) {
    if (posix <= 0) return "--/-- --:--";
    Cal c = toCal(posix);
    return strfmt("%02d/%02d %02d:%02d", c.d, c.mo, c.h, c.mi);
}

std::string formatStamp(int64_t posix) {
    Cal c = toCal(posix > 0 ? posix : nowPosix());
    return strfmt("%04d%02d%02d_%02d%02d%02d", c.y, c.mo, c.d, c.h, c.mi, c.s);
}

std::string formatDuration(int64_t s) {
    if (s < 0) s = -s;
    if (s < 60) return strfmt("%lld s", (long long)s);
    if (s < 3600) return strfmt("%lld min", (long long)(s / 60));
    if (s < 86400) return strfmt("%lld h", (long long)(s / 3600));
    return strfmt("%lld dias", (long long)(s / 86400));
}

std::string formatAgo(int64_t posix) {
    if (posix <= 0) return "";
    int64_t d = nowPosix() - posix;
    if (d < 0) return "agora";
    if (d < 60) return "agora mesmo";
    return "há " + formatDuration(d);
}

std::string formatSize(uint64_t b) {
    if (b < 1024) return strfmt("%llu B", (unsigned long long)b);
    if (b < 1024ull * 1024ull) return strfmt("%.1f KB", b / 1024.0);
    if (b < 1024ull * 1024ull * 1024ull) return strfmt("%.1f MB", b / (1024.0 * 1024.0));
    return strfmt("%.2f GB", b / (1024.0 * 1024.0 * 1024.0));
}

} // namespace fnsd
