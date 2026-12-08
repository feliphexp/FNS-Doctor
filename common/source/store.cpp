// FNS Doctor - report scanner, timeline grouping, status persistence & cleanup
#include "fnsd/core.hpp"

#include <algorithm>

namespace fnsd {

namespace {

int64_t extractFilenameTimestamp(const std::string& name) {
    size_t us = name.find('_');
    if (us == std::string::npos || us < 9 || us > 12) return 0;
    for (size_t i = 0; i < us; ++i) {
        if (!isdigit((unsigned char)name[i])) return 0;
    }
    long long ts = atoll(name.substr(0, us).c_str());
    return ts > 1000000000LL ? (int64_t)ts : 0;
}

void scanFolder(const std::string& folder, Source src, bool archived, int maxFiles, std::vector<CrashReport>& out) {
    if (!dirExists(folder)) return;
    auto files = listDir(folder, true);
    int64_t maxValidTs = nowPosix() + 86400; // ignore bogus future FAT32 mtimes

    auto effectiveTs = [maxValidTs](const DirEntry& e) -> int64_t {
        int64_t fnTs = extractFilenameTimestamp(e.name);
        if (fnTs > 0) return fnTs;
        if (e.mtime > 0 && e.mtime <= maxValidTs) return e.mtime;
        return 0;
    };

    // Sort newest first by filename POSIX timestamp (primary) then valid mtime then name
    std::sort(files.begin(), files.end(), [&](const DirEntry& a, const DirEntry& b) {
        int64_t ta = effectiveTs(a);
        int64_t tb = effectiveTs(b);
        if (ta != tb) return ta > tb;
        return a.name > b.name;
    });

    int added = 0;
    for (const auto& f : files) {
        if (f.isDir) continue;
        if (f.size == 0) continue;
        // Skip hidden/temp/image files (Atmosphere saves .jpg screenshots next to .log)
        std::string low = toLower(f.name);
        if (startsWith(f.name, ".") || endsWith(low, ".tmp") ||
            endsWith(low, ".jpg") || endsWith(low, ".jpeg") || endsWith(low, ".png")) continue;
        // Skip Atmosphere's own crash_reports/dumps/ or non-report files if any
        if (src == Source::Crash && !(endsWith(low, ".log") || endsWith(low, ".txt"))) continue;

        CrashReport r;
        r.archived = archived;
        parseReportFile(joinPath(folder, f.name), src, r);
        if (r.timestamp > maxValidTs) r.timestamp = 0;
        out.push_back(std::move(r));
        if (++added >= maxFiles) break;
    }
}

} // namespace

void ReportStore::scan(bool includeArchive) {
    entries.clear();
    scanFolder(paths::CrashReports, Source::Crash, false, maxPerFolder, entries);
    scanFolder(paths::FatalErrors,  Source::Fatal, false, maxPerFolder, entries);
    scanFolder(paths::FatalReports, Source::Fatal, false, maxPerFolder, entries);
    scanFolder(paths::ErptReports,  Source::Erpt,  false, maxPerFolder, entries);

    if (includeArchive) {
        scanFolder(joinPath(paths::Archive, "crash_reports"), Source::Crash, true, maxPerFolder, entries);
        scanFolder(joinPath(paths::Archive, "fatal_errors"),  Source::Fatal, true, maxPerFolder, entries);
        scanFolder(joinPath(paths::Archive, "erpt_reports"),  Source::Erpt,  true, maxPerFolder, entries);
    }

    std::sort(entries.begin(), entries.end(), [](const CrashReport& a, const CrashReport& b) {
        if (a.timestamp != b.timestamp) return a.timestamp > b.timestamp;
        return a.fileName > b.fileName;
    });
}

void ReportStore::buildGroups(bool collapseRepeats) {
    groups.clear();
    if (entries.empty()) return;

    if (!collapseRepeats) {
        for (int i = 0; i < (int)entries.size(); ++i) {
            ReportGroup g;
            g.members.push_back(i);
            g.events.push_back(i);
            g.primary = i;
            g.first = entries[i].timestamp;
            g.last = entries[i].timestamp;
            groups.push_back(std::move(g));
        }
        return;
    }

    // Group consecutive reports with identical signature & archived state
    for (int i = 0; i < (int)entries.size(); ++i) {
        const auto& r = entries[i];
        std::string sig = r.signature();
        if (!groups.empty()) {
            auto& prev = groups.back();
            const auto& p = entries[prev.primary];
            if (p.archived == r.archived && p.signature() == sig) {
                prev.members.push_back(i);
                prev.events.push_back(i);
                if (r.timestamp > 0 && (prev.first == 0 || r.timestamp < prev.first)) prev.first = r.timestamp;
                if (r.timestamp > prev.last) prev.last = r.timestamp;
                continue;
            }
        }
        ReportGroup g;
        g.members.push_back(i);
        g.events.push_back(i);
        g.primary = i;
        g.first = r.timestamp;
        g.last = r.timestamp;
        groups.push_back(std::move(g));
    }
}

void ReportStore::loadState() {
    statusMap_.clear();
    std::string text;
    if (!readFile(paths::State, text)) return;
    json::Value root;
    if (!json::parse(text, root) || !root.isObject()) return;
    if (const json::Value* sm = root.get("statuses"); sm && sm->isObject()) {
        for (size_t i = 0; i < sm->keys.size(); ++i) {
            if (sm->vals[i].isString()) statusMap_[sm->keys[i]] = sm->vals[i].s;
        }
    }
}

bool ReportStore::saveState() const {
    json::Value root = json::Value::makeObject();
    root.set("version", json::Value::makeNumber(1));
    json::Value sm = json::Value::makeObject();
    for (const auto& kv : statusMap_) {
        sm.set(kv.first, json::Value::makeString(kv.second));
    }
    root.set("statuses", sm);
    return writeFile(paths::State, json::serialize(root, true));
}

Status ReportStore::status(const CrashReport& r) const {
    if (r.archived) return Status::Archived;
    auto it = statusMap_.find(r.key());
    if (it != statusMap_.end()) return statusFromKey(it->second);
    return Status::New;
}

Status ReportStore::groupStatus(const ReportGroup& g) const {
    if (g.primary < 0 || g.primary >= (int)entries.size()) return Status::New;
    return status(entries[g.primary]);
}

void ReportStore::setStatus(const CrashReport& r, Status s) {
    statusMap_[r.key()] = statusKey(s);
    saveState();
}

void ReportStore::setGroupStatus(const ReportGroup& g, Status s) {
    for (int idx : g.members) {
        if (idx >= 0 && idx < (int)entries.size()) {
            statusMap_[entries[idx].key()] = statusKey(s);
        }
    }
    saveState();
}

bool ReportStore::archiveEntry(int idx) {
    if (idx < 0 || idx >= (int)entries.size()) return false;
    auto& r = entries[idx];
    if (r.archived) return true;
    std::string dstDir = joinPath(paths::Archive, sourceFolder(r.source));
    std::string dst = joinPath(dstDir, r.fileName);
    if (pathExists(dst)) dst = joinPath(dstDir, formatStamp(nowPosix()) + "_" + r.fileName);
    if (!movePath(r.path, dst)) return false;
    statusMap_.erase(r.key());
    r.path = dst;
    r.fileName = baseName(dst);
    r.archived = true;
    statusMap_[r.key()] = statusKey(Status::Archived);
    saveState();
    return true;
}

bool ReportStore::deleteEntry(int idx) {
    if (idx < 0 || idx >= (int)entries.size()) return false;
    auto& r = entries[idx];
    if (!removeRecursive(r.path)) return false;
    statusMap_.erase(r.key());
    saveState();
    return true;
}

int ReportStore::archiveResolved() {
    int count = 0;
    for (int i = 0; i < (int)entries.size(); ++i) {
        if (!entries[i].archived && status(entries[i]) == Status::Resolved) {
            if (archiveEntry(i)) ++count;
        }
    }
    return count;
}

int ReportStore::deleteOlderThan(int days) {
    int64_t cutoff = nowPosix() - (int64_t)days * 86400;
    int count = 0;
    for (int i = 0; i < (int)entries.size(); ++i) {
        if (entries[i].timestamp > 0 && entries[i].timestamp < cutoff) {
            if (deleteEntry(i)) ++count;
        }
    }
    return count;
}

int ReportStore::purgeArchive() {
    int count = 0;
    for (int i = 0; i < (int)entries.size(); ++i) {
        if (entries[i].archived) {
            if (deleteEntry(i)) ++count;
        }
    }
    return count;
}

int ReportStore::countForProgram(uint64_t tid) const {
    if (tid == 0) return 0;
    int c = 0;
    for (const auto& e : entries) {
        if (e.hasProgramId && e.programId == tid) ++c;
    }
    return c;
}

} // namespace fnsd
