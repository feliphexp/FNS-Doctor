// FNS Doctor - Tesla Overlay (.ovl) to inspect the latest crash without leaving the game
#define TESLA_INIT_IMPL
#include <tesla.hpp>

#include "fnsd/core.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace {

struct OverlayCtx {
    fnsd::Environment env;
    fnsd::ReportStore store;
    std::string feedback;

    void reload() {
        store.maxPerFolder = 30; // Keep memory footprint tiny inside nx-ovlloader
        fnsd::loadSignatures(fnsd::paths::Signatures);
        fnsd::queryVersions(env);
        fnsd::scanEnvironment(env);
        store.loadState();
        store.scan(false); // Only active reports in overlay
        store.buildGroups(true);
    }
};

std::shared_ptr<OverlayCtx> g_ctx;

std::vector<std::string> wrapApprox(const std::string& text, size_t maxChars) {
    std::vector<std::string> out;
    if (text.empty()) return out;
    for (const auto& para : fnsd::splitLines(text)) {
        std::string line;
        size_t pos = 0;
        while (pos < para.size()) {
            size_t sp = para.find(' ', pos);
            std::string word = (sp == std::string::npos) ? para.substr(pos) : para.substr(pos, sp - pos);
            if (!line.empty() && line.size() + 1 + word.size() > maxChars) {
                out.push_back(line);
                line = word;
            } else {
                line = line.empty() ? word : (line + " " + word);
            }
            if (sp == std::string::npos) break;
            pos = sp + 1;
        }
        if (!line.empty()) out.push_back(line);
    }
    return out;
}

class GuiCrashDetail;

class GuiConfirmAction : public tsl::Gui {
public:
    GuiConfirmAction(fnsd::Action act, int groupIdx) : act_(std::move(act)), groupIdx_(groupIdx) {}

    virtual tsl::elm::Element* createUI() override {
        auto* frame = new tsl::elm::OverlayFrame("Confirmar Ação", "FNS Doctor Overlay");
        auto* list = new tsl::elm::List();

        auto lines = wrapApprox(act_.detail.empty() ? act_.label : act_.detail, 38);
        std::string title = act_.label;
        bool reboot = act_.needsReboot;

        list->addItem(new tsl::elm::CustomDrawer([title, lines, reboot](tsl::gfx::Renderer* r, s32 x, s32 y, s32 w, s32 h) {
            r->drawString(title.c_str(), false, x + 8, y + 24, 19, r->a(tsl::style::color::ColorHighlight));
            s32 cy = y + 52;
            for (size_t i = 0; i < lines.size() && i < 4; ++i) {
                r->drawString(lines[i].c_str(), false, x + 8, cy, 16, r->a(tsl::style::color::ColorText));
                cy += 22;
            }
            if (reboot) {
                r->drawString("AVISO: Requer reiniciar o Switch!", false, x + 8, cy + 12, 16, r->a({0xF, 0xB, 0x3, 0xF}));
            }
        }), 175);

        auto* btnOk = new tsl::elm::ListItem("Confirmar e executar");
        btnOk->setClickListener([this](u64 keys) {
            if (keys & HidNpadButton_A) {
                auto res = fnsd::executeAction(act_);
                g_ctx->feedback = res.message;
                g_ctx->reload();
                tsl::goBack();
                return true;
            }
            return false;
        });
        list->addItem(btnOk);

        auto* btnCancel = new tsl::elm::ListItem("Cancelar");
        btnCancel->setClickListener([](u64 keys) {
            if (keys & HidNpadButton_A) {
                tsl::goBack();
                return true;
            }
            return false;
        });
        list->addItem(btnCancel);

        frame->setContent(list);
        return frame;
    }

private:
    fnsd::Action act_;
    int groupIdx_ = 0;
};

class GuiRecentList : public tsl::Gui {
public:
    virtual tsl::elm::Element* createUI() override {
        auto* frame = new tsl::elm::OverlayFrame("Histórico Recente",
                                                 fnsd::strfmt("%zu grupos encontrados", g_ctx->store.groups.size()));
        auto* list = new tsl::elm::List();

        if (g_ctx->store.groups.empty()) {
            list->addItem(new tsl::elm::ListItem("Nenhum crash encontrado"));
        } else {
            size_t lim = std::min<size_t>(g_ctx->store.groups.size(), 15);
            for (size_t i = 0; i < lim; ++i) {
                const auto& g = g_ctx->store.groups[i];
                const auto& r = g_ctx->store.entries[g.primary];
                std::string label = fnsd::titleDisplay(r.programId, r.processName);
                std::string val = r.errorCode.empty() ? fnsd::sourceLabel(r.source) : r.errorCode;
                if (g.eventCount() > 1) val += fnsd::strfmt(" x%d", g.eventCount());
                auto* item = new tsl::elm::ListItem(label, val);
                int idx = (int)i;
                item->setClickListener([idx](u64 keys) {
                    if (keys & HidNpadButton_A) {
                        tsl::changeTo<GuiCrashDetail>(idx);
                        return true;
                    }
                    return false;
                });
                list->addItem(item);
            }
        }

        frame->setContent(list);
        return frame;
    }
};

class GuiCrashDetail : public tsl::Gui {
public:
    explicit GuiCrashDetail(int groupIdx = 0) : groupIdx_(groupIdx) {}

    virtual tsl::elm::Element* createUI() override {
        std::string sub = fnsd::strfmt("v%s | HOS %s | AMS %s",
                                       fnsd::kVersion,
                                       g_ctx->env.hosVersion.c_str(),
                                       g_ctx->env.amsVersion.c_str());
        auto* frame = new tsl::elm::OverlayFrame("FNS Doctor", sub);
        auto* list = new tsl::elm::List();

        if (g_ctx->store.groups.empty()) {
            list->addItem(new tsl::elm::CustomDrawer([](tsl::gfx::Renderer* r, s32 x, s32 y, s32 w, s32 h) {
                r->drawString("Nenhum crash registrado!", false, x + 8, y + 32, 20, r->a({0x4, 0xD, 0x6, 0xF}));
                r->drawString("Sem relatórios ativos no cartão SD.", false, x + 8, y + 60, 16, r->a(tsl::style::color::ColorDescription));
            }), 90);
            frame->setContent(list);
            return frame;
        }

        if (groupIdx_ < 0 || groupIdx_ >= (int)g_ctx->store.groups.size()) groupIdx_ = 0;
        const auto& g = g_ctx->store.groups[groupIdx_];
        const auto& r = g_ctx->store.entries[g.primary];
        auto diag = fnsd::diagnose(r, g.eventCount(), g_ctx->env);
        auto st = g_ctx->store.groupStatus(g);

        std::string hdrTitle = (groupIdx_ == 0) ? "Último Crash" : fnsd::strfmt("Crash #%d", groupIdx_ + 1);
        if (g.eventCount() > 1) hdrTitle += fnsd::strfmt(" (repetido %dx)", g.eventCount());
        list->addItem(new tsl::elm::CategoryHeader(hdrTitle));

        std::string meta = fnsd::strfmt("%s  |  %s  |  %s",
                                        fnsd::formatShortDateTime(r.timestamp).c_str(),
                                        r.errorCode.empty() ? fnsd::sourceLabel(r.source) : r.errorCode.c_str(),
                                        fnsd::statusLabel(st));
        auto causeLines = wrapApprox("Causa: " + diag.cause, 38);
        auto suspLines  = wrapApprox(diag.suspect.summary, 38);
        std::string headline = diag.headline;
        std::string feedback = g_ctx->feedback;
        g_ctx->feedback.clear();

        list->addItem(new tsl::elm::CustomDrawer([meta, headline, causeLines, suspLines, feedback](tsl::gfx::Renderer* ren, s32 x, s32 y, s32 w, s32 h) {
            s32 cy = y + 20;
            ren->drawString(meta.c_str(), false, x + 8, cy, 15, ren->a(tsl::style::color::ColorDescription));
            cy += 24;
            ren->drawString(headline.c_str(), false, x + 8, cy, 18, ren->a(tsl::style::color::ColorHighlight), w - 16);
            cy += 26;
            for (size_t i = 0; i < causeLines.size() && i < 2; ++i) {
                ren->drawString(causeLines[i].c_str(), false, x + 8, cy, 15, ren->a(tsl::style::color::ColorText));
                cy += 20;
            }
            cy += 4;
            for (size_t i = 0; i < suspLines.size() && i < 2; ++i) {
                ren->drawString(suspLines[i].c_str(), false, x + 8, cy, 14, ren->a(tsl::style::color::ColorDescription));
                cy += 18;
            }
            if (!feedback.empty()) {
                cy += 6;
                ren->drawString(feedback.c_str(), false, x + 8, cy, 14, ren->a({0x4, 0xD, 0x6, 0xF}), w - 16);
            }
        }), feedback.empty() ? 165 : 190);

        list->addItem(new tsl::elm::CategoryHeader("Ações Rápidas"));

        // Executable recommended actions (up to 2)
        int addedActs = 0;
        for (const auto& act : diag.actions) {
            if (!act.executable()) continue;
            auto* item = new tsl::elm::ListItem(act.label, "Ação");
            fnsd::Action copy = act;
            int gi = groupIdx_;
            item->setClickListener([copy, gi](u64 keys) {
                if (keys & HidNpadButton_A) {
                    tsl::changeTo<GuiConfirmAction>(copy, gi);
                    return true;
                }
                return false;
            });
            list->addItem(item);
            if (++addedActs >= 2) break;
        }

        // Mark Resolved
        auto* btnStatus = new tsl::elm::ListItem("Marcar como Resolvido", fnsd::statusLabel(st));
        btnStatus->setClickListener([this, btnStatus](u64 keys) {
            if (keys & HidNpadButton_A) {
                const auto& grp = g_ctx->store.groups[groupIdx_];
                g_ctx->store.setGroupStatus(grp, fnsd::Status::Resolved);
                btnStatus->setValue("Resolvido");
                return true;
            }
            return false;
        });
        list->addItem(btnStatus);

        // Export summary
        auto* btnExport = new tsl::elm::ListItem("Exportar resumo para SD", ".txt");
        btnExport->setClickListener([this, btnExport](u64 keys) {
            if (keys & HidNpadButton_A) {
                const auto& grp = g_ctx->store.groups[groupIdx_];
                const auto& rep = g_ctx->store.entries[grp.primary];
                auto d = fnsd::diagnose(rep, grp.eventCount(), g_ctx->env);
                std::string outPath;
                if (fnsd::exportSummary(rep, d, g_ctx->env, grp.eventCount(), outPath)) {
                    btnExport->setValue("Salvo!");
                } else {
                    btnExport->setValue("Erro");
                }
                return true;
            }
            return false;
        });
        list->addItem(btnExport);

        // Open recent history list (when on root latest view)
        if (groupIdx_ == 0 && g_ctx->store.groups.size() > 1) {
            auto* btnHist = new tsl::elm::ListItem("Ver histórico recente",
                                                   fnsd::strfmt("%zu", g_ctx->store.groups.size()));
            btnHist->setClickListener([](u64 keys) {
                if (keys & HidNpadButton_A) {
                    tsl::changeTo<GuiRecentList>();
                    return true;
                }
                return false;
            });
            list->addItem(btnHist);
        }

        frame->setContent(list);
        return frame;
    }

private:
    int groupIdx_ = 0;
};

class FnsDoctorOverlay : public tsl::Overlay {
public:
    virtual void initServices() override {
        tsl::hlp::doWithSmSession([] {
            timeInitialize();
        });
        fsdevMountSdmc();
        g_ctx = std::make_shared<OverlayCtx>();
        g_ctx->reload();
    }

    virtual void exitServices() override {
        g_ctx.reset();
        fsdevUnmountAll();
        timeExit();
    }

    virtual void onShow() override {
        if (g_ctx) g_ctx->reload();
    }

    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {
        return initially<GuiCrashDetail>(0);
    }
};

} // namespace

int main(int argc, char** argv) {
    return tsl::loop<FnsDoctorOverlay>(argc, argv);
}
