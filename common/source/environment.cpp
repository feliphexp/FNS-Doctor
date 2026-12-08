// FNS Doctor - environment scanning (versions, contents/sysmodules, overlays, themes)
#include "fnsd/core.hpp"

#include <algorithm>
#include <cstring>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace fnsd {

std::string packedVersionString(uint32_t packed) {
    if (packed == 0) return "?";
    return strfmt("%u.%u.%u", (packed >> 16) & 0xFF, (packed >> 8) & 0xFF, packed & 0xFF);
}

const ContentEntry* Environment::findContent(uint64_t tid) const {
    for (const auto& c : contents) {
        if (c.tid == tid) return &c;
    }
    return nullptr;
}

std::vector<const ContentEntry*> Environment::activeSysmodules() const {
    std::vector<const ContentEntry*> out;
    for (const auto& c : contents) {
        if (c.isSysmodule() && c.boot2) out.push_back(&c);
    }
    return out;
}

const OverlayEntry* Environment::newestOverlay() const {
    const OverlayEntry* best = nullptr;
    for (const auto& o : overlays) {
        if (!best || o.mtime > best->mtime) best = &o;
    }
    return best;
}

void queryVersions(Environment& env) {
#ifdef __SWITCH__
    // HOS version via setsys (assumed initialized by caller/appInit)
    SetSysFirmwareVersion fw{};
    if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) {
        env.hosVersion = fw.display_version;
        env.hosPacked = ((uint32_t)fw.major << 16) | ((uint32_t)fw.minor << 8) | (uint32_t)fw.micro;
    }

    // Atmosphere Exosphere config items via spl
    // 65000 = ExosphereApiVersion: bits 56..63 major, 48..55 minor, 40..47 micro, 32..39 target_fw_maj?
    // Actually in Atmosphere:
    //   65000 (ExosphereApiVersion): (maj << 56) | (min << 48) | (mic << 40) | (target_fw << 8) | ...
    //   65001 (ExosphereGitCommitHash)
    //   65007 (ExosphereEmummcType): 0 = sysMMC, >0 = emuMMC
    bool splOwned = false;
    if (R_SUCCEEDED(splInitialize())) splOwned = true;
    if (splOwned) {
        u64 val = 0;
        if (R_SUCCEEDED(splGetConfig((SplConfigItem)65000, &val))) {
            uint32_t maj = (uint32_t)((val >> 56) & 0xFF);
            uint32_t min = (uint32_t)((val >> 48) & 0xFF);
            uint32_t mic = (uint32_t)((val >> 40) & 0xFF);
            env.amsPacked = (maj << 16) | (min << 8) | mic;
            env.amsVersion = strfmt("%u.%u.%u", maj, min, mic);
            env.amsTargetFw = (uint32_t)((val >> 8) & 0xFFFFFF);
            env.amsKnown = true;
        }
        u64 hash = 0;
        if (R_SUCCEEDED(splGetConfig((SplConfigItem)65001, &hash)) && hash != 0) {
            env.amsHash = strfmt("%08X", (uint32_t)(hash & 0xFFFFFFFFu));
        }
        u64 emu = 0;
        if (R_SUCCEEDED(splGetConfig((SplConfigItem)65007, &emu))) {
            env.emummc = (emu != 0);
        }
        splExit();
    }
#else
    (void)env;
#endif
}

static bool isThemeTid(uint64_t tid) {
    // qlaunch, playerSelect, myPage, set, auth, overlayDisp, lockscreen/etc.
    return tid == 0x0100000000001000ull ||
           tid == 0x0100000000001007ull ||
           tid == 0x0100000000001013ull ||
           tid == 0x010000000000100Eull ||
           tid == 0x0100000000001001ull;
}

static bool hasSzsFiles(const std::string& dir, int depth = 1) {
    if (!dirExists(dir) || depth < 0) return false;
    int checked = 0;
    for (const auto& e : listDir(dir, false)) {
        if (++checked > 48) break;
        std::string full = joinPath(dir, e.name);
        if (e.isDir) {
            if (depth > 0 && hasSzsFiles(full, depth - 1)) return true;
        } else {
            if (endsWith(toLower(e.name), ".szs")) return true;
        }
    }
    return false;
}

static int64_t fastContentMtime(const std::string& dir) {
    int64_t best = fileMTime(dir);
    auto check = [&](const char* sub) {
        int64_t t = fileMTime(joinPath(dir, sub));
        if (t > best) best = t;
    };
    check("exefs.nsp");
    check("flags/boot2.flag");
    check("boot2.flag");
    check("romfs");
    check("romfs/lyt");
    check("exefs");
    check("cheats");
    return best;
}

void scanEnvironment(Environment& env) {
    env.contents.clear();
    env.overlays.clear();
    env.themeInstalled = false;
    env.themeMtime = 0;
    env.themeTids.clear();

    // 1. Scan /atmosphere/contents/
    for (const auto& e : listDir(paths::Contents, false)) {
        uint64_t tid = 0;
        if (e.name.size() != 16 || !parseHexU64(e.name, tid)) continue;
        std::string fullPath = joinPath(paths::Contents, e.name);
        if (!dirExists(fullPath)) continue;

        ContentEntry c;
        c.tid = tid;
        c.path = fullPath;
        // Avoid calling nsGetApplicationControlData for every mod folder during startup scan
        auto& sig = signatures();
        auto sit = sig.titles.find(tid);
        if (sit != sig.titles.end()) c.name = sit->second;
        else {
            std::string bn = builtinTitleName(tid);
            c.name = bn.empty() ? hex16(tid) : bn;
        }
        c.hasExefsNsp = fileExists(joinPath(c.path, "exefs.nsp"));
        c.hasExefsDir = dirExists(joinPath(c.path, "exefs"));
        c.hasRomfs = dirExists(joinPath(c.path, "romfs")) || fileExists(joinPath(c.path, "romfs.bin"));
        c.hasCheats = dirExists(joinPath(c.path, "cheats"));

        std::string flagNew = joinPath(c.path, "flags/boot2.flag");
        std::string flagOld = joinPath(c.path, "boot2.flag");
        std::string flagOff = joinPath(c.path, "flags/boot2.flag.fnsd-off");
        std::string flagOffOld = joinPath(c.path, "boot2.flag.fnsd-off");
        c.boot2 = fileExists(flagNew) || fileExists(flagOld);
        c.disabledByUs = !c.boot2 && (fileExists(flagOff) || fileExists(flagOffOld));
        c.mtime = fastContentMtime(c.path);

        // Check for custom themes (romfs/lyt/*.szs in system applets like qlaunch)
        if (isThemeTid(tid) && c.hasRomfs) {
            std::string lyt = joinPath(c.path, "romfs/lyt");
            if (hasSzsFiles(lyt, 0) || hasSzsFiles(joinPath(c.path, "romfs"), 0)) {
                env.themeInstalled = true;
                env.themeTids.push_back(tid);
                if (c.mtime > env.themeMtime) env.themeMtime = c.mtime;
            }
        }

        env.contents.push_back(std::move(c));
    }

    std::sort(env.contents.begin(), env.contents.end(), [](const ContentEntry& a, const ContentEntry& b) {
        if (a.isSysmodule() != b.isSysmodule()) return a.isSysmodule();
        if (a.boot2 != b.boot2) return a.boot2;
        return toLower(a.name) < toLower(b.name);
    });

    // 2. Scan /switch/.overlays/
    for (const auto& e : listDir(paths::Overlays, true)) {
        if (e.isDir) continue;
        if (!endsWith(toLower(e.name), ".ovl")) continue;
        OverlayEntry o;
        o.path = joinPath(paths::Overlays, e.name);
        o.name = e.name;
        o.mtime = e.mtime;
        o.size = e.size;
        env.overlays.push_back(std::move(o));
    }

    std::sort(env.overlays.begin(), env.overlays.end(), [](const OverlayEntry& a, const OverlayEntry& b) {
        return a.mtime > b.mtime;
    });
}

} // namespace fnsd
