// FNS Doctor - crash diagnosis engine & suspect module analyzer
#include "fnsd/core.hpp"

#include <algorithm>

namespace fnsd {

const char* targetLabel(Target t) {
    switch (t) {
        case Target::HomeMenu:     return "Menu HOME";
        case Target::Sysmodule:    return "Sysmodule";
        case Target::Overlay:      return "Overlay (Tesla)";
        case Target::Game:         return "Jogo / App";
        case Target::Theme:        return "Tema customizado";
        case Target::SystemModule: return "Módulo do sistema";
        case Target::Homebrew:     return "Homebrew";
        case Target::Atmosphere:   return "Atmosphère";
        case Target::Unknown:      return "Desconhecido";
    }
    return "?";
}

const char* severityLabel(Severity s) {
    switch (s) {
        case Severity::Low:      return "Baixa";
        case Severity::Medium:   return "Média";
        case Severity::High:     return "Alta";
        case Severity::Critical: return "Crítica";
    }
    return "?";
}

namespace {

Severity parseSeverity(const std::string& s) {
    std::string l = toLower(s);
    if (l == "low" || l == "baixa") return Severity::Low;
    if (l == "high" || l == "alta") return Severity::High;
    if (l == "critical" || l == "critica" || l == "crítica") return Severity::Critical;
    return Severity::Medium;
}

bool isSystemRuntimeModule(const std::string& m) {
    if (m.empty()) return true;
    std::string l = toLower(m);
    return l == "nnsdk" || l == "sdk" || l == "rtld" || l == "multimedia" ||
           startsWith(l, "subsdk") || startsWith(l, "nn::") || l == "libnx";
}

bool matchErrorPattern(const std::string& code, const std::string& pat) {
    if (code.empty() || pat.empty()) return false;
    if (pat == code) return true;
    if (endsWith(pat, "*")) {
        return startsWith(code, pat.substr(0, pat.size() - 1));
    }
    return false;
}

std::string titleKindKey(TitleKind k) {
    switch (k) {
        case TitleKind::SystemModule:        return "system_module";
        case TitleKind::SystemApplet:        return "system_applet";
        case TitleKind::AtmosphereComponent: return "atmosphere";
        case TitleKind::HomebrewSysmodule:   return "sysmodule";
        case TitleKind::Overlay:             return "overlay";
        case TitleKind::Application:         return "application";
        case TitleKind::Unknown:             return "unknown";
    }
    return "unknown";
}

bool ruleMatches(const Rule& rule, const CrashReport& r, int repeatCount, const Environment& env, TitleKind kind, bool hasMods) {
    if (rule.minRepeat > 0 && repeatCount < rule.minRepeat) return false;
    if (rule.requiresTheme && !env.themeInstalled) return false;
    if (rule.requiresMods && !hasMods) return false;

    if (!rule.programIds.empty()) {
        if (!r.hasProgramId) return false;
        bool found = false;
        for (uint64_t tid : rule.programIds) if (tid == r.programId) { found = true; break; }
        if (!found) return false;
    }

    if (!rule.errorCodes.empty()) {
        bool found = false;
        for (const auto& pat : rule.errorCodes) {
            if (matchErrorPattern(r.errorCode, pat)) { found = true; break; }
        }
        if (!found) return false;
    }

    if (!rule.exceptions.empty()) {
        bool found = false;
        for (const auto& ex : rule.exceptions) {
            if (icontains(r.exceptionType, ex) || icontains(r.exceptionDetail, ex)) { found = true; break; }
        }
        if (!found) return false;
    }

    if (!rule.sources.empty()) {
        bool found = false;
        std::string src = toLower(sourceLabel(r.source));
        for (const auto& s : rule.sources) if (iequals(s, src)) { found = true; break; }
        if (!found) return false;
    }

    if (!rule.titleKinds.empty()) {
        bool found = false;
        std::string kk = titleKindKey(kind);
        for (const auto& tk : rule.titleKinds) if (iequals(tk, kk)) { found = true; break; }
        if (!found) return false;
    }

    if (!rule.modulesAny.empty()) {
        auto mods = r.involvedModules();
        bool found = false;
        for (const auto& need : rule.modulesAny) {
            for (const auto& m : mods) if (icontains(m, need)) { found = true; break; }
            for (const auto& m : r.modules) if (icontains(m.name, need)) { found = true; break; }
            if (icontains(r.processName, need)) found = true;
            if (found) break;
        }
        if (!found) return false;
    }

    if (!rule.textAny.empty()) {
        bool found = false;
        for (const auto& need : rule.textAny) {
            if (icontains(r.dyingMessage, need) || icontains(r.exceptionDetail, need) ||
                icontains(r.processName, need) || icontains(r.fileName, need)) {
                found = true; break;
            }
            for (const auto& kv : r.fields) {
                if (icontains(kv.key, need) || icontains(kv.value, need)) { found = true; break; }
            }
            if (found) break;
        }
        if (!found) return false;
    }

    return true;
}

Suspect analyzeSuspect(const CrashReport& r, Target target) {
    Suspect s;
    std::string pcMod = r.pc.module;
    if (pcMod.empty() && !r.lr.module.empty()) pcMod = r.lr.module;
    s.module = pcMod;

    if (!pcMod.empty() && !isSystemRuntimeModule(pcMod)) {
        s.pcIsThirdParty = true;
    }

    // Look for first non-system module in LR / stack trace
    auto checkAddr = [&](const Address& a) {
        if (!s.callerModule.empty()) return;
        if (!a.module.empty() && a.module != s.module && !isSystemRuntimeModule(a.module)) {
            s.callerModule = a.module;
        }
    };
    checkAddr(r.lr);
    for (const auto& a : r.stackTrace) checkAddr(a);

    if (!s.module.empty()) {
        if (s.pcIsThirdParty) {
            s.summary = strfmt("A falha ocorreu diretamente no módulo '%s' (+0x%lX).",
                               s.module.c_str(), (unsigned long)r.pc.offset);
        } else if (!s.callerModule.empty()) {
            s.summary = strfmt("O crash disparou dentro da biblioteca de sistema '%s', mas foi chamado por '%s' (provável gatilho).",
                               s.module.c_str(), s.callerModule.c_str());
        } else if (target == Target::Game || target == Target::Homebrew) {
            s.summary = strfmt("Falha na biblioteca do sistema '%s' durante execução do aplicativo.", s.module.c_str());
        } else {
            s.summary = strfmt("Falha em componente do sistema '%s' (+0x%lX).",
                               s.module.c_str(), (unsigned long)r.pc.offset);
        }
    } else if (!r.processName.empty()) {
        s.summary = strfmt("Sem símbolos no stack trace; processo afetado: %s.", r.processName.c_str());
    } else {
        s.summary = "Relatório sem stack trace detalhado (comum em ERPT ou dumps binários sem símbolos).";
    }
    return s;
}

void addUniqueAction(std::vector<Action>& list, const Action& a) {
    for (const auto& ex : list) {
        if (ex.type == a.type && ex.tid == a.tid && ex.target == a.target && ex.label == a.label) return;
    }
    list.push_back(a);
}

} // namespace

Diagnosis diagnose(const CrashReport& r, int repeatCount, const Environment& env) {
    Diagnosis d;
    d.error = r.hasResult ? describeResult(r.result) : ErrorInfo{};
    d.exceptionText = exceptionExplanation(r.exceptionType);

    TitleKind kind = r.hasProgramId ? classifyTitle(r.programId) : TitleKind::Unknown;
    d.targetName = titleDisplay(r.programId, r.processName);

    // Base target classification
    if (r.hasProgramId && r.programId == 0x0100000000001000ull) {
        d.target = Target::HomeMenu;
    } else if (r.hasProgramId && (r.programId == 0x420000000007E51Aull || r.programId == 0x010000000000100Cull)) {
        d.target = Target::Overlay;
    } else if (r.hasProgramId && r.programId == 0x010000000000100Dull) {
        d.target = Target::Homebrew;
    } else if (kind == TitleKind::HomebrewSysmodule) {
        d.target = Target::Sysmodule;
    } else if (kind == TitleKind::Application) {
        d.target = Target::Game;
    } else if (kind == TitleKind::AtmosphereComponent) {
        d.target = Target::Atmosphere;
    } else if (kind == TitleKind::SystemModule || kind == TitleKind::SystemApplet) {
        d.target = Target::SystemModule;
    } else {
        d.target = Target::Unknown;
    }

    d.suspect = analyzeSuspect(r, d.target);

    const ContentEntry* ce = r.hasProgramId ? env.findContent(r.programId) : nullptr;
    bool hasMods = ce && (ce->hasRomfs || ce->hasExefsDir || ce->hasCheats);

    // Track recent SD changes around the crash timestamp (within 48h before crash)
    int64_t refTs = r.timestamp > 0 ? r.timestamp : nowPosix();
    const int64_t window = 48 * 3600;
    if (env.themeInstalled && env.themeMtime > 0 && refTs - env.themeMtime >= -600 && refTs - env.themeMtime <= window) {
        d.recentChanges.push_back("Tema customizado modificado em " + formatShortDateTime(env.themeMtime));
    }
    for (const auto& o : env.overlays) {
        if (o.mtime > 0 && refTs - o.mtime >= -600 && refTs - o.mtime <= window) {
            d.recentChanges.push_back("Overlay " + o.name + " atualizado em " + formatShortDateTime(o.mtime));
            if (d.recentChanges.size() >= 4) break;
        }
    }
    for (const auto& c : env.contents) {
        if (c.mtime > 0 && refTs - c.mtime >= -600 && refTs - c.mtime <= window) {
            if (c.isSysmodule() && c.boot2) {
                d.recentChanges.push_back("Sysmodule " + c.name + " modificado em " + formatShortDateTime(c.mtime));
            } else if (r.hasProgramId && c.tid == r.programId) {
                d.recentChanges.push_back("Mods/conteúdo de " + c.name + " modificados em " + formatShortDateTime(c.mtime));
            }
            if (d.recentChanges.size() >= 6) break;
        }
    }

    uint32_t mod = r.hasResult ? resultModule(r.result) : 0;
    uint32_t desc = r.hasResult ? resultDescription(r.result) : 0;
    auto activeSyms = env.activeSysmodules();

    // -----------------------------------------------------------------------
    // 1. Evaluate rules from signatures.json (extensible local DB)
    // -----------------------------------------------------------------------
    const Rule* bestRule = nullptr;
    for (const auto& rule : signatures().rules) {
        if (ruleMatches(rule, r, repeatCount, env, kind, hasMods)) {
            d.matchedRules.push_back(rule.id.empty() ? rule.title : rule.id);
            if (!bestRule) bestRule = &rule;
        }
    }

    // -----------------------------------------------------------------------
    // 2. Built-in heuristic rules (high-value Switch / Atmosphere patterns)
    // -----------------------------------------------------------------------
    bool heuristicHit = false;

    // Pattern A: qlaunch crash with custom theme installed
    if (r.hasProgramId && r.programId == 0x0100000000001000ull && env.themeInstalled) {
        d.target = Target::Theme;
        d.headline = "Menu HOME (qlaunch) travou com tema customizado ativo";
        d.cause = "Tema incompatível com o firmware atual (" + env.hosVersion + ")";
        d.explanation = "Foi detectado um tema customizado instalado em /atmosphere/contents/0100000000001000. "
                        "Após atualizar o firmware do Switch, temas antigos quase sempre quebram o Menu HOME em loop.";
        d.confidence = repeatCount >= 2 ? 95 : 88;
        d.severity = Severity::High;
        heuristicHit = true;

        Action qa;
        qa.type = ActionType::QuarantineTheme;
        qa.label = "Mover tema para quarentena";
        qa.detail = "Move as pastas de tema do Menu HOME para quarentena sem apagar nada permanentemente.";
        qa.invasiveness = 2;
        qa.needsReboot = true;
        addUniqueAction(d.actions, qa);
    }

    // Pattern B: Out of memory / sessions / handles / resources
    if (!heuristicHit && r.hasResult &&
        ((mod == 1 && (desc == 7 || desc == 103 || desc == 104 || desc == 105 || desc == 132 || desc == 259)) ||
         (mod == 21 && (desc == 1 || desc == 3 || desc == 5)) ||
         (mod == 2 && desc >= 3200 && desc <= 3499))) {
        d.headline = "Esgotamento de memória ou sessões do sistema";
        d.cause = strfmt("Recursos do sistema esgotados (%s) — %zu sysmodule(s) ativo(s)",
                         d.error.name.c_str(), activeSyms.size());
        d.explanation = "O Horizon OS possui memória e slots de serviço limitados para sysmodules em segundo plano. "
                        "Ter vários sysmodules/overlays ativos simultaneamente provoca este erro.";
        d.confidence = activeSyms.size() >= 3 ? 90 : 75;
        d.severity = Severity::High;
        heuristicHit = true;

        for (const auto* s : activeSyms) {
            if (isEssentialTitle(s->tid)) continue;
            Action a;
            a.type = ActionType::DisableSysmodule;
            a.tid = s->tid;
            a.label = "Desativar sysmodule: " + s->name;
            a.detail = "Desativa o carregamento automático (boot2.flag) deste sysmodule para liberar memória.";
            a.invasiveness = 2;
            a.needsReboot = true;
            addUniqueAction(d.actions, a);
            if (d.actions.size() >= 3) break;
        }
    }

    // Pattern C: Homebrew sysmodule crashed directly
    if (!heuristicHit && kind == TitleKind::HomebrewSysmodule && r.hasProgramId) {
        d.target = Target::Sysmodule;
        d.headline = "Sysmodule " + d.targetName + " travou";
        d.cause = "Incompatibilidade de versão, conflito ou bug interno no sysmodule " + d.targetName;
        d.explanation = "O processo que falhou é um sysmodule homebrew rodando em segundo plano. "
                        "Desativá-lo temporariamente é a forma mais rápida e segura de restaurar a estabilidade.";
        d.confidence = 92;
        d.severity = repeatCount >= 2 ? Severity::High : Severity::Medium;
        heuristicHit = true;

        if (!isEssentialTitle(r.programId)) {
            if (ce && ce->boot2) {
                Action dis;
                dis.type = ActionType::DisableSysmodule;
                dis.tid = r.programId;
                dis.label = "Desativar " + d.targetName + " no boot";
                dis.detail = "Renomeia flags/boot2.flag para impedir que o sysmodule inicie no próximo boot.";
                dis.invasiveness = 2;
                dis.needsReboot = true;
                addUniqueAction(d.actions, dis);
            }
            if (ce) {
                Action q;
                q.type = ActionType::QuarantinePath;
                q.target = ce->path;
                q.label = "Mover pasta do sysmodule para quarentena";
                q.detail = "Move " + displayPath(ce->path) + " para a quarentena do FNS Doctor.";
                q.invasiveness = 3;
                q.needsReboot = true;
                addUniqueAction(d.actions, q);
            }
        }
    }

    // Pattern D: Tesla / Overlay crash
    if (!heuristicHit && d.target == Target::Overlay) {
        d.headline = "Falha no carregador de overlays (Tesla)";
        d.cause = "Overlay (.ovl) incompatível com o firmware atual ou falta de memória no overlayDisp";
        d.explanation = "O erro ocorreu no nx-ovlloader ou overlayDisp. Isso costuma acontecer após atualizar o firmware/Atmosphère "
                        "com algum arquivo .ovl antigo em /switch/.overlays/.";
        d.confidence = 86;
        d.severity = Severity::Medium;
        heuristicHit = true;

        if (const OverlayEntry* ovl = env.newestOverlay()) {
            Action qo;
            qo.type = ActionType::QuarantineOverlay;
            qo.target = ovl->path;
            qo.label = "Quarentenar overlay recente: " + ovl->name;
            qo.detail = "Move " + displayPath(ovl->path) + " para quarentena.";
            qo.invasiveness = 2;
            qo.needsReboot = true;
            addUniqueAction(d.actions, qo);
        }
        if (const ContentEntry* ovlLoader = env.findContent(0x420000000007E51Aull); ovlLoader && ovlLoader->boot2) {
            Action dis;
            dis.type = ActionType::DisableSysmodule;
            dis.tid = 0x420000000007E51Aull;
            dis.label = "Desativar nx-ovlloader (Tesla)";
            dis.detail = "Desativa o carregamento do Tesla Menu até atualizar os overlays.";
            dis.invasiveness = 3;
            dis.needsReboot = true;
            addUniqueAction(d.actions, dis);
        }
    }

    // Pattern E: Loader signature / sigpatches error (2009-0011, 2009-0012)
    if (!heuristicHit && r.hasResult && mod == 9 && (desc == 11 || desc == 12 || desc == 54)) {
        d.headline = "Falha na verificação de assinatura (Loader)";
        d.cause = "Sigpatches ou sys-patch ausentes ou desatualizados para HOS " + env.hosVersion;
        d.explanation = "O Loader recusou iniciar o conteúdo por assinatura inválida (" + r.errorCode + "). "
                        "Atualize os patches de assinatura (ou o sysmodule sys-patch) compatíveis com sua versão do Atmosphère e firmware.";
        d.confidence = 92;
        d.severity = Severity::High;
        heuristicHit = true;

        Action info;
        info.type = ActionType::Info;
        info.label = "Atualizar sigpatches / sys-patch";
        info.detail = "Verifique se o sys-patch está ativo ou atualize os patches para o Atmosphère " + env.amsVersion + ".";
        info.invasiveness = 1;
        addUniqueAction(d.actions, info);
    }

    // Pattern F: SD Card / Filesystem corruption (2002-2000..2499 or 4000..4999)
    if (!heuristicHit && r.hasResult && mod == 2 && ((desc >= 2000 && desc <= 2499) || (desc >= 4000 && desc <= 4999))) {
        d.headline = (desc < 2500) ? "Erro de leitura/escrita no cartão SD" : "Dados ou conteúdo corrompidos";
        d.cause = d.error.name + " (" + r.errorCode + ")";
        d.explanation = d.error.explanation +
                        " Evite usar cartão SD formatado em exFAT no Switch (prefira FAT32) e verifique o cartão no PC.";
        d.confidence = 85;
        d.severity = Severity::High;
        heuristicHit = true;

        if (hasMods && ce) {
            Action q;
            q.type = ActionType::QuarantinePath;
            q.target = ce->path;
            q.label = "Quarentenar mods/romfs de " + d.targetName;
            q.detail = "Move " + displayPath(ce->path) + " para testar sem mods.";
            q.invasiveness = 2;
            q.needsReboot = false;
            addUniqueAction(d.actions, q);
        }
    }

    // Pattern G: Game crash with mods / cheats installed in /atmosphere/contents/<tid>
    if (!heuristicHit && d.target == Target::Game && hasMods && ce) {
        d.headline = "O jogo " + d.targetName + " travou com mods/cheats ativos";
        d.cause = "Conflito de mods (RomFS/ExeFS) ou cheats com a versão instalada do jogo";
        d.explanation = "Foram encontrados arquivos extras em " + displayPath(ce->path) +
                        " (mods ou cheats). Após atualizar um jogo, mods/cheats antigos são a causa número 1 de crash.";
        d.confidence = 84;
        d.severity = Severity::Medium;
        heuristicHit = true;

        Action q;
        q.type = ActionType::QuarantinePath;
        q.target = ce->path;
        q.label = "Mover mods/cheats deste jogo para quarentena";
        q.detail = "Move " + displayPath(ce->path) + " para testar o jogo limpo (pode restaurar depois).";
        q.invasiveness = 2;
        q.needsReboot = false;
        addUniqueAction(d.actions, q);
    }

    // Pattern H: Firmware / Atmosphere mismatch or Bad SVC / VersionMismatch
    if (!heuristicHit &&
        ((r.hasResult && mod == 420 && desc == 2) ||
         (r.hasResult && mod == 1 && desc == 127) ||
         icontains(r.exceptionType, "Bad SVC") ||
         icontains(r.exceptionType, "Undefined System Call"))) {
        d.headline = "Incompatibilidade de versão de firmware ou Atmosphère";
        d.cause = "Binário, sysmodule ou patch compilado para outra versão do Horizon OS";
        d.explanation = "O sistema rejeitou uma chamada ou versão de API. Isso ocorre tipicamente logo após atualizar "
                        "o firmware do Switch sem atualizar o Atmosphère ou os sysmodules instalados.";
        d.confidence = 82;
        d.severity = Severity::High;
        heuristicHit = true;

        Action info;
        info.type = ActionType::Info;
        info.label = "Atualizar Atmosphère e sysmodules";
        info.detail = "Versão atual: HOS " + env.hosVersion + " / Atmosphère " + env.amsVersion + ".";
        info.invasiveness = 1;
        addUniqueAction(d.actions, info);
    }

    // -----------------------------------------------------------------------
    // 3. Apply matched signatures.json rule (override if higher priority or no heuristic hit)
    // -----------------------------------------------------------------------
    if (bestRule && (!heuristicHit || bestRule->priority >= 80)) {
        d.headline = bestRule->title;
        if (!bestRule->explanation.empty()) d.explanation = bestRule->explanation;
        if (d.cause.empty() || bestRule->priority >= 80) d.cause = bestRule->title;
        d.severity = parseSeverity(bestRule->severity);
        d.confidence = std::max(d.confidence, 85);
        heuristicHit = true;

        for (const auto& step : bestRule->steps) {
            Action info;
            info.type = ActionType::Info;
            info.label = step;
            info.invasiveness = 1;
            addUniqueAction(d.actions, info);
        }
        for (const auto& ra : bestRule->actions) {
            Action a;
            a.label = ra.label;
            a.invasiveness = 2;
            if (ra.type == "quarantine_theme" && env.themeInstalled) {
                a.type = ActionType::QuarantineTheme;
                if (a.label.empty()) a.label = "Mover tema para quarentena";
                a.needsReboot = true;
                addUniqueAction(d.actions, a);
            } else if (ra.type == "disable_sysmodule") {
                uint64_t tid = 0;
                if (ra.target == "$program_id" && r.hasProgramId) tid = r.programId;
                else parseHexU64(ra.target, tid);
                if (tid && !isEssentialTitle(tid)) {
                    const ContentEntry* s = env.findContent(tid);
                    if (s && s->boot2) {
                        a.type = ActionType::DisableSysmodule;
                        a.tid = tid;
                        if (a.label.empty()) a.label = "Desativar " + s->name;
                        a.needsReboot = true;
                        addUniqueAction(d.actions, a);
                    }
                }
            } else if (ra.type == "quarantine" || ra.type == "quarantine_mods") {
                std::string p = ra.target;
                if (p == "$content_dir" && ce) p = ce->path;
                if (!p.empty() && pathExists(p) && isSafeQuarantineTarget(p)) {
                    a.type = ActionType::QuarantinePath;
                    a.target = p;
                    if (a.label.empty()) a.label = "Mover " + displayPath(p) + " para quarentena";
                    a.invasiveness = 3;
                    a.needsReboot = (d.target != Target::Game);
                    addUniqueAction(d.actions, a);
                }
            } else if (ra.type == "quarantine_overlay") {
                if (const OverlayEntry* ovl = env.newestOverlay()) {
                    a.type = ActionType::QuarantineOverlay;
                    a.target = ovl->path;
                    if (a.label.empty()) a.label = "Quarentenar overlay: " + ovl->name;
                    a.needsReboot = true;
                    addUniqueAction(d.actions, a);
                }
            } else if (ra.type == "info" && !a.label.empty()) {
                a.type = ActionType::Info;
                a.invasiveness = 1;
                addUniqueAction(d.actions, a);
            }
        }
    }

    // -----------------------------------------------------------------------
    // 4. Fallback generic diagnosis if nothing specific matched
    // -----------------------------------------------------------------------
    if (!heuristicHit) {
        if (d.target == Target::HomeMenu) {
            d.headline = "O Menu HOME (qlaunch) travou";
            d.cause = r.hasResult ? (d.error.module + ": " + d.error.name) : "Exceção no Menu HOME";
            d.explanation = "O qlaunch encontrou um erro inesperado. Mesmo sem tema detectado, sysmodules ou patches de UI podem interferir no Menu HOME.";
            d.confidence = 65;
            d.severity = Severity::High;
        } else if (d.target == Target::Game) {
            d.headline = "O jogo " + d.targetName + " fechou com erro";
            d.cause = !r.exceptionType.empty() ? ("Exceção " + r.exceptionType) :
                      (r.hasResult ? (d.error.module + ": " + d.error.name) : "Falha interna do aplicativo");
            d.explanation = !d.exceptionText.empty() ? d.exceptionText : d.error.explanation;
            d.confidence = 60;
            d.severity = Severity::Medium;
        } else if (d.target == Target::Atmosphere) {
            d.headline = "Componente do Atmosphère (" + d.targetName + ") falhou";
            d.cause = r.hasResult ? (d.error.module + ": " + d.error.name) : "Erro interno no Atmosphère";
            d.explanation = "Um módulo do Atmosphère apresentou falha. Verifique se a pasta /atmosphere está íntegra e atualizada para o firmware " + env.hosVersion + ".";
            d.confidence = 65;
            d.severity = Severity::High;
        } else {
            d.headline = "Falha em " + d.targetName;
            d.cause = r.hasResult ? (d.error.module + " - " + d.error.name) :
                      (!r.exceptionType.empty() ? r.exceptionType : "Erro não classificado");
            d.explanation = !d.error.explanation.empty() ? d.error.explanation :
                            (!d.exceptionText.empty() ? d.exceptionText : "Consulte os detalhes técnicos ou exporte o resumo para análise.");
            d.confidence = 45;
            d.severity = Severity::Medium;
        }
    }

    // -----------------------------------------------------------------------
    // 5. Contextual notes & safe fallback suggestions
    // -----------------------------------------------------------------------
    if (repeatCount >= 3) {
        d.notes.push_back(strfmt("Falha recorrente: ocorreu %d vezes com a mesma assinatura (possível loop).", repeatCount));
        if (d.severity == Severity::Low) d.severity = Severity::Medium;
        else if (d.severity == Severity::Medium) d.severity = Severity::High;
    }
    if (env.amsKnown && env.hosPacked && env.amsTargetFw && env.hosPacked > env.amsTargetFw + 0x100) {
        d.notes.push_back("Atmosphère alvo (" + packedVersionString(env.amsTargetFw) + ") pode estar abaixo do HOS (" + env.hosVersion + ").");
    }
    if (activeSyms.size() >= 5) {
        d.notes.push_back(strfmt("Você tem %zu sysmodules ativos no boot — isso consome bastante memória do sistema.", activeSyms.size()));
    }
    if (!r.dyingMessage.empty()) {
        d.notes.push_back("Mensagem final do processo: " + r.dyingMessage);
    }

    // Always offer a safe informational tip if no actions were added
    if (d.actions.empty()) {
        Action tip;
        tip.type = ActionType::Info;
        tip.label = "Reinicie e verifique se o erro se repete";
        tip.detail = "Se persistir, desative sysmodules recentes na aba Ferramentas ou exporte o resumo para suporte.";
        tip.invasiveness = 1;
        d.actions.push_back(tip);
    }

    // Sort actions: safest (lowest invasiveness) first, executable before info on tie
    std::stable_sort(d.actions.begin(), d.actions.end(), [](const Action& a, const Action& b) {
        if (a.invasiveness != b.invasiveness) return a.invasiveness < b.invasiveness;
        return a.executable() > b.executable();
    });

    return d;
}

} // namespace fnsd
