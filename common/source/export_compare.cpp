// FNS Doctor - support summary export & crash comparison
#include "fnsd/core.hpp"

#include <algorithm>

namespace fnsd {

std::string buildSupportSummary(const CrashReport& r, const Diagnosis& d, const Environment& env, int repeatCount) {
    std::string out;
    out += "========================================================\n";
    out += strfmt("  FNS Doctor v%s - Resumo de Diagnóstico para Suporte\n", kVersion);
    out += "========================================================\n\n";

    out += "[SISTEMA]\n";
    out += "  Horizon OS (HOS): " + env.hosVersion + "\n";
    out += "  Atmosphère:       " + env.amsVersion + (env.amsHash.empty() ? "" : (" (" + env.amsHash + ")")) + "\n";
    out += std::string("  Modo:             ") + (env.emummc ? "emuMMC" : "sysMMC") + "\n";
    out += strfmt("  Tema instalado:   %s\n", env.themeInstalled ? "Sim" : "Não");
    auto syms = env.activeSysmodules();
    out += strfmt("  Sysmodules ativos (%zu):", syms.size());
    if (syms.empty()) {
        out += " nenhum\n";
    } else {
        out += "\n";
        for (const auto* s : syms) {
            out += strfmt("    - %s (%s)\n", s->name.c_str(), hex16(s->tid).c_str());
        }
    }

    out += "\n[INCIDENTE]\n";
    out += "  Arquivo:          " + displayPath(r.path) + "\n";
    out += "  Fonte:            " + std::string(sourceLabel(r.source)) + "\n";
    out += "  Data/Hora:        " + formatDateTime(r.timestamp, true) + "\n";
    if (repeatCount > 1) out += strfmt("  Repetições:       %dx (mesma assinatura)\n", repeatCount);
    out += "  Alvo:             " + std::string(targetLabel(d.target)) + " - " + d.targetName + "\n";
    if (r.hasProgramId) out += "  Title ID:         " + hex16(r.programId) + "\n";
    if (!r.processName.empty()) out += "  Processo:         " + r.processName + "\n";
    if (!r.errorCode.empty()) {
        out += strfmt("  Código de erro:   %s (0x%08X) - %s / %s\n",
                      r.errorCode.c_str(), r.result, d.error.module.c_str(), d.error.name.c_str());
    }
    if (!r.exceptionType.empty()) out += "  Exceção:          " + r.exceptionType + "\n";
    if (!r.dyingMessage.empty()) out += "  Dying Message:    " + r.dyingMessage + "\n";

    out += "\n[DIAGNÓSTICO]\n";
    out += "  Resumo:           " + d.headline + "\n";
    out += "  Causa provável:   " + d.cause + "\n";
    out += strfmt("  Confiança:        %d%%  |  Severidade: %s\n", d.confidence, severityLabel(d.severity));
    out += "  Explicação:       " + d.explanation + "\n";
    out += "  Módulo suspeito:  " + d.suspect.summary + "\n";

    if (!d.recentChanges.empty()) {
        out += "\n[ALTERAÇÕES RECENTES NO SD]\n";
        for (const auto& rc : d.recentChanges) out += "  - " + rc + "\n";
    }

    if (!d.actions.empty()) {
        out += "\n[AÇÕES RECOMENDADAS]\n";
        for (size_t i = 0; i < d.actions.size(); ++i) {
            out += strfmt("  %zu. %s\n", i + 1, d.actions[i].label.c_str());
            if (!d.actions[i].detail.empty()) out += "     " + d.actions[i].detail + "\n";
        }
    }

    out += "\n[TRECHO TÉCNICO]\n";
    if (r.pc.valid) out += "  PC: " + r.pc.raw + "\n";
    if (r.lr.valid) out += "  LR: " + r.lr.raw + "\n";
    if (r.sp.valid) out += "  SP: " + r.sp.raw + "\n";
    if (!r.stackTrace.empty()) {
        out += "  Stack Trace (topo):\n";
        size_t lim = std::min<size_t>(r.stackTrace.size(), 12);
        for (size_t i = 0; i < lim; ++i) {
            out += strfmt("    #%02zu %s\n", i, r.stackTrace[i].raw.c_str());
        }
    }
    if (!r.modules.empty()) {
        out += "  Módulos carregados:\n";
        size_t lim = std::min<size_t>(r.modules.size(), 16);
        for (size_t i = 0; i < lim; ++i) {
            const auto& m = r.modules[i];
            out += strfmt("    - %s (%016lX-%016lX)\n",
                          m.name.empty() ? "(sem nome)" : m.name.c_str(),
                          (unsigned long)m.start, (unsigned long)m.end);
        }
    }
    out += "\nGerado por FNS Doctor (Nintendo Switch Homebrew)\n";
    return out;
}

bool exportSummary(const CrashReport& r, const Diagnosis& d, const Environment& env, int repeatCount, std::string& outPath) {
    std::string tag = !r.errorCode.empty() ? r.errorCode : (r.hasProgramId ? hex16(r.programId) : "crash");
    std::string fname = "fns_doctor_" + formatStamp(nowPosix()) + "_" + tag + ".txt";
    outPath = joinPath(paths::Exports, fname);
    return writeFile(outPath, buildSupportSummary(r, d, env, repeatCount));
}

std::vector<CompareRow> compareReports(const CrashReport& a, const Diagnosis& da, const CrashReport& b, const Diagnosis& db) {
    std::vector<CompareRow> rows;
    auto add = [&](const std::string& lbl, const std::string& va, const std::string& vb) {
        rows.push_back({lbl, va.empty() ? "-" : va, vb.empty() ? "-" : vb, va != vb});
    };
    add("Arquivo", a.fileName, b.fileName);
    add("Data/Hora", formatDateTime(a.timestamp), formatDateTime(b.timestamp));
    add("Fonte", sourceLabel(a.source), sourceLabel(b.source));
    add("Alvo", targetLabel(da.target), targetLabel(db.target));
    add("Programa", da.targetName, db.targetName);
    add("Title ID", a.hasProgramId ? hex16(a.programId) : "-", b.hasProgramId ? hex16(b.programId) : "-");
    add("Processo", a.processName, b.processName);
    add("Código de erro", a.errorCode, b.errorCode);
    add("Módulo do erro", da.error.module, db.error.module);
    add("Exceção", a.exceptionType, b.exceptionType);
    add("PC (módulo)",
        a.pc.module.empty() ? (a.pc.valid ? hex16(a.pc.addr) : "-") : strfmt("%s+0x%lX", a.pc.module.c_str(), (unsigned long)a.pc.offset),
        b.pc.module.empty() ? (b.pc.valid ? hex16(b.pc.addr) : "-") : strfmt("%s+0x%lX", b.pc.module.c_str(), (unsigned long)b.pc.offset));
    add("Suspeito", da.suspect.callerModule.empty() ? da.suspect.module : da.suspect.callerModule,
                    db.suspect.callerModule.empty() ? db.suspect.module : db.suspect.callerModule);
    add("Causa provável", da.cause, db.cause);
    return rows;
}

void compareModules(const CrashReport& a, const CrashReport& b, std::vector<std::string>& onlyA, std::vector<std::string>& onlyB) {
    onlyA.clear();
    onlyB.clear();
    auto ma = a.involvedModules();
    auto mb = b.involvedModules();
    for (const auto& m : a.modules) if (!m.name.empty() && std::find(ma.begin(), ma.end(), m.name) == ma.end()) ma.push_back(m.name);
    for (const auto& m : b.modules) if (!m.name.empty() && std::find(mb.begin(), mb.end(), m.name) == mb.end()) mb.push_back(m.name);

    for (const auto& x : ma) if (std::find(mb.begin(), mb.end(), x) == mb.end()) onlyA.push_back(x);
    for (const auto& x : mb) if (std::find(ma.begin(), ma.end(), x) == ma.end()) onlyB.push_back(x);
}

} // namespace fnsd
