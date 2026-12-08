// FNS Doctor - safe guided actions & quarantine manager
#include "fnsd/core.hpp"

#include <algorithm>

namespace fnsd {

bool isSafeQuarantineTarget(const std::string& path) {
    // Only allow quarantining under /atmosphere/contents/<tid> or /switch/.overlays/<file>
    if (startsWith(path, std::string(paths::Contents) + "/")) {
        std::string rest = path.substr(std::string(paths::Contents).size() + 1);
        // Reject path traversal or top-level essential Atmosphere components
        if (rest.empty() || rest.find("..") != std::string::npos) return false;
        size_t slash = rest.find('/');
        std::string tidStr = (slash == std::string::npos) ? rest : rest.substr(0, slash);
        uint64_t tid = 0;
        if (tidStr.size() == 16 && parseHexU64(tidStr, tid)) {
            // Allow quarantining qlaunch/applet themes (romfs) even though qlaunch is essential,
            // because /atmosphere/contents/0100000000001000 is ONLY user overrides on SD, not NAND.
            if (tid == 0x010041544D530000ull) return false; // ams_mitm
            return true;
        }
        return false;
    }
    if (startsWith(path, std::string(paths::Overlays) + "/")) {
        std::string rest = path.substr(std::string(paths::Overlays).size() + 1);
        if (rest.empty() || rest.find("..") != std::string::npos || rest.find('/') != std::string::npos) return false;
        return endsWith(toLower(rest), ".ovl");
    }
    return false;
}

ActionResult setSysmoduleBoot(uint64_t tid, bool enable) {
    ActionResult res;
    if (isEssentialTitle(tid)) {
        res.message = "Este componente é essencial para o sistema e não pode ser desativado.";
        return res;
    }
    std::string dir = joinPath(paths::Contents, hex16(tid));
    if (!dirExists(dir)) {
        res.message = "Pasta do sysmodule não encontrada no cartão SD.";
        return res;
    }

    std::string flagNew = joinPath(dir, "flags/boot2.flag");
    std::string flagOff = joinPath(dir, "flags/boot2.flag.fnsd-off");
    std::string flagOld = joinPath(dir, "boot2.flag");
    std::string flagOffOld = joinPath(dir, "boot2.flag.fnsd-off");

    if (!enable) {
        bool moved = false;
        if (fileExists(flagNew)) moved = movePath(flagNew, flagOff) || moved;
        if (fileExists(flagOld)) moved = movePath(flagOld, flagOffOld) || moved;
        if (!moved) {
            res.message = "Este sysmodule já estava desativado (boot2.flag não encontrado).";
            return res;
        }
        res.ok = true;
        res.needsReboot = true;
        res.message = "Sysmodule " + titleDisplay(tid) + " desativado. Reinicie o console para aplicar.";
        return res;
    } else {
        bool restored = false;
        if (fileExists(flagOff)) restored = movePath(flagOff, flagNew) || restored;
        if (fileExists(flagOffOld)) restored = movePath(flagOffOld, flagOld) || restored;
        if (!restored) {
            // Create a fresh flags/boot2.flag
            if (writeFile(flagNew, "")) restored = true;
        }
        if (!restored) {
            res.message = "Falha ao reativar boot2.flag.";
            return res;
        }
        res.ok = true;
        res.needsReboot = true;
        res.message = "Sysmodule " + titleDisplay(tid) + " reativado. Reinicie o console para aplicar.";
        return res;
    }
}

namespace {
bool loadManifest(std::vector<QuarantineItem>& items) {
    items.clear();
    std::string text;
    if (!readFile(paths::QuarantineManifest, text)) return false;
    json::Value root;
    if (!json::parse(text, root) || !root.isArray()) return false;
    for (const auto& v : root.arr) {
        if (!v.isObject()) continue;
        QuarantineItem it;
        it.id = v.str("id");
        it.original = v.str("original");
        it.stored = v.str("stored");
        it.reason = v.str("reason");
        it.date = (int64_t)v.num("date", 0);
        if (!it.id.empty() && !it.stored.empty()) items.push_back(std::move(it));
    }
    return true;
}

bool saveManifest(const std::vector<QuarantineItem>& items) {
    json::Value arr = json::Value::makeArray();
    for (const auto& it : items) {
        json::Value o = json::Value::makeObject();
        o.set("id", json::Value::makeString(it.id));
        o.set("original", json::Value::makeString(it.original));
        o.set("stored", json::Value::makeString(it.stored));
        o.set("reason", json::Value::makeString(it.reason));
        o.set("date", json::Value::makeNumber((double)it.date));
        arr.push(o);
    }
    return writeFile(paths::QuarantineManifest, json::serialize(arr, true));
}
} // namespace

ActionResult quarantinePath(const std::string& path, const std::string& reason) {
    ActionResult res;
    if (!isSafeQuarantineTarget(path)) {
        res.message = "Caminho bloqueado por segurança: só é permitido quarentenar /atmosphere/contents/ ou /switch/.overlays/.";
        return res;
    }
    if (!pathExists(path)) {
        res.message = "Caminho não encontrado: " + displayPath(path);
        return res;
    }

    int64_t now = nowPosix();
    std::string base = baseName(path);
    std::string id = formatStamp(now) + "_" + base;
    std::string dst = joinPath(paths::Quarantine, id);
    int suffix = 1;
    while (pathExists(dst)) {
        id = strfmt("%s_%d_%s", formatStamp(now).c_str(), suffix++, base.c_str());
        dst = joinPath(paths::Quarantine, id);
    }

    if (!movePath(path, dst)) {
        res.message = "Falha ao mover " + displayPath(path) + " para quarentena.";
        return res;
    }

    std::vector<QuarantineItem> items;
    loadManifest(items);
    QuarantineItem qi;
    qi.id = id;
    qi.original = path;
    qi.stored = dst;
    qi.reason = reason;
    qi.date = now;
    items.push_back(qi);
    saveManifest(items);

    res.ok = true;
    res.needsReboot = true;
    res.message = "Movido para quarentena: " + displayPath(path) + ". Reinicie o console se necessário.";
    return res;
}

std::vector<QuarantineItem> listQuarantine() {
    std::vector<QuarantineItem> items;
    loadManifest(items);
    // Keep only items that still exist on disk
    std::vector<QuarantineItem> valid;
    for (auto& it : items) {
        if (pathExists(it.stored)) valid.push_back(std::move(it));
    }
    std::sort(valid.begin(), valid.end(), [](const QuarantineItem& a, const QuarantineItem& b) {
        return a.date > b.date;
    });
    return valid;
}

ActionResult restoreQuarantine(const std::string& id) {
    ActionResult res;
    std::vector<QuarantineItem> items;
    loadManifest(items);
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].id == id) {
            if (!pathExists(items[i].stored)) {
                items.erase(items.begin() + i);
                saveManifest(items);
                res.message = "Item não existe mais na quarentena.";
                return res;
            }
            if (pathExists(items[i].original)) {
                res.message = "Já existe um arquivo/pasta em " + displayPath(items[i].original) + ".";
                return res;
            }
            if (!movePath(items[i].stored, items[i].original)) {
                res.message = "Falha ao restaurar para " + displayPath(items[i].original) + ".";
                return res;
            }
            std::string orig = items[i].original;
            items.erase(items.begin() + i);
            saveManifest(items);
            res.ok = true;
            res.needsReboot = true;
            res.message = "Restaurado para " + displayPath(orig) + ". Reinicie se aplicável.";
            return res;
        }
    }
    res.message = "Item de quarentena não encontrado.";
    return res;
}

ActionResult deleteQuarantine(const std::string& id) {
    ActionResult res;
    std::vector<QuarantineItem> items;
    loadManifest(items);
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].id == id) {
            removeRecursive(items[i].stored);
            items.erase(items.begin() + i);
            saveManifest(items);
            res.ok = true;
            res.message = "Item removido permanentemente da quarentena.";
            return res;
        }
    }
    res.message = "Item não encontrado.";
    return res;
}

ActionResult executeAction(const Action& a) {
    ActionResult res;
    switch (a.type) {
        case ActionType::Info:
            res.ok = true;
            res.message = a.detail.empty() ? a.label : a.detail;
            return res;

        case ActionType::DisableSysmodule:
            return setSysmoduleBoot(a.tid, false);

        case ActionType::EnableSysmodule:
            return setSysmoduleBoot(a.tid, true);

        case ActionType::QuarantinePath:
        case ActionType::QuarantineOverlay:
            return quarantinePath(a.target, a.label);

        case ActionType::QuarantineTheme: {
            static const uint64_t kThemeTids[] = {
                0x0100000000001000ull,
                0x0100000000001007ull,
                0x0100000000001013ull,
                0x010000000000100Eull,
                0x0100000000001001ull,
            };
            int moved = 0;
            for (uint64_t tid : kThemeTids) {
                std::string p = joinPath(paths::Contents, hex16(tid));
                if (dirExists(joinPath(p, "romfs"))) {
                    ActionResult r = quarantinePath(p, "Tema customizado do Menu HOME");
                    if (r.ok) ++moved;
                }
            }
            if (moved == 0) {
                res.message = "Nenhuma pasta de tema encontrada em /atmosphere/contents/.";
                return res;
            }
            res.ok = true;
            res.needsReboot = true;
            res.message = strfmt("%d pasta(s) de tema movida(s) para quarentena. Reinicie o Switch.", moved);
            return res;
        }
    }
    res.message = "Ação desconhecida.";
    return res;
}

} // namespace fnsd
