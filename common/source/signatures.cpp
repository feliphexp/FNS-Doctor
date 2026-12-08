// FNS Doctor - extensible local signatures.json loader
#include "fnsd/core.hpp"

#include <algorithm>

namespace fnsd {

namespace {
Signatures g_sig;
}

Signatures& signatures() {
    return g_sig;
}

bool installDefaultSignatures(const std::string& romfsPath, bool overwrite) {
    if (!overwrite && fileExists(paths::Signatures)) return true;
    std::string data;
    if (!readFile(romfsPath, data, 4u * 1024u * 1024u)) return false;
    return writeFile(paths::Signatures, data);
}

bool loadSignatures(const std::string& path) {
    g_sig = Signatures{};
    g_sig.path = path;

    std::string text;
    if (!readFile(path, text, 4u * 1024u * 1024u)) {
        g_sig.error = "Arquivo não encontrado: " + displayPath(path);
        return false;
    }

    json::Value root;
    std::string err;
    if (!json::parse(text, root, &err) || !root.isObject()) {
        g_sig.error = err.empty() ? "JSON inválido" : err;
        return false;
    }

    g_sig.version = (int)root.num("version", 1);

    // 1. Custom Title IDs
    if (const json::Value* titles = root.get("titles"); titles && titles->isObject()) {
        for (size_t i = 0; i < titles->keys.size(); ++i) {
            uint64_t tid = 0;
            if (parseHexU64(titles->keys[i], tid) && titles->vals[i].isString()) {
                g_sig.titles[tid] = titles->vals[i].s;
            }
        }
    }

    // 2. Custom Error Codes
    if (const json::Value* errs = root.get("errors"); errs && errs->isObject()) {
        for (size_t i = 0; i < errs->keys.size(); ++i) {
            const std::string& code = errs->keys[i];
            const json::Value& v = errs->vals[i];
            if (v.isObject()) {
                g_sig.errors[code] = {v.str("name", code), v.str("explanation", "")};
            } else if (v.isString()) {
                g_sig.errors[code] = {code, v.s};
            }
        }
    }

    // 3. Diagnostic Rules
    if (const json::Value* rules = root.get("rules"); rules && rules->isArray()) {
        for (const auto& rv : rules->arr) {
            if (!rv.isObject()) continue;
            Rule r;
            r.id = rv.str("id");
            r.title = rv.str("title");
            r.explanation = rv.str("explanation");
            r.severity = rv.str("severity", "medium");
            r.priority = (int)rv.num("priority", 50);

            if (const json::Value* m = rv.get("match"); m && m->isObject()) {
                for (const auto& s : m->strList("program_ids")) {
                    uint64_t tid = 0;
                    if (parseHexU64(s, tid)) r.programIds.push_back(tid);
                }
                r.errorCodes = m->strList("error_codes");
                r.exceptions = m->strList("exceptions");
                r.modulesAny = m->strList("modules_any");
                r.textAny = m->strList("text_any");
                r.titleKinds = m->strList("title_kinds");
                r.sources = m->strList("sources");
                r.minRepeat = (int)m->num("min_repeat", 0);
                r.requiresTheme = m->boolean("requires_theme", false);
                r.requiresMods = m->boolean("requires_mods", false);
            }

            r.steps = rv.strList("steps");
            if (const json::Value* acts = rv.get("actions"); acts && acts->isArray()) {
                for (const auto& av : acts->arr) {
                    if (!av.isObject()) continue;
                    RuleAction ra;
                    ra.type = av.str("type", "info");
                    ra.target = av.str("target");
                    ra.label = av.str("label");
                    if (!ra.label.empty() || !ra.type.empty()) r.actions.push_back(std::move(ra));
                }
            }
            if (!r.title.empty()) g_sig.rules.push_back(std::move(r));
        }
    }

    std::sort(g_sig.rules.begin(), g_sig.rules.end(), [](const Rule& a, const Rule& b) {
        return a.priority > b.priority;
    });

    g_sig.loaded = true;
    return true;
}

} // namespace fnsd
