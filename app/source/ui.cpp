// FNS Doctor - Horizon OS-inspired SDL2 UI implementation
#include "ui.hpp"

#include <algorithm>
#include <cstring>

namespace fnsd::ui {

namespace {
// Horizon OS Dark palette
constexpr SDL_Color kBgMain     = {38, 38, 42, 255};
constexpr SDL_Color kBgSide     = {28, 28, 32, 255};
constexpr SDL_Color kBgHeader   = {24, 24, 28, 255};
constexpr SDL_Color kBgCard     = {50, 50, 56, 255};
constexpr SDL_Color kBgCardHi   = {56, 68, 76, 255};
constexpr SDL_Color kBgCardDark = {34, 34, 38, 255};
constexpr SDL_Color kDivider    = {72, 72, 80, 255};
constexpr SDL_Color kAccent     = {0, 224, 198, 255};
constexpr SDL_Color kAccentBlue = {56, 168, 255, 255};
constexpr SDL_Color kText       = {242, 242, 245, 255};
constexpr SDL_Color kTextSec    = {182, 184, 192, 255};
constexpr SDL_Color kTextMuted  = {128, 130, 140, 255};
constexpr SDL_Color kGreen      = {76, 217, 100, 255};
constexpr SDL_Color kAmber      = {255, 184, 77, 255};
constexpr SDL_Color kRed        = {255, 90, 95, 255};
constexpr SDL_Color kDarkText   = {18, 20, 24, 255};

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kHeaderH = 62;
constexpr int kFooterH = 54;
constexpr int kSideW   = 248;
constexpr int kContentX = kSideW + 22;
constexpr int kContentY = kHeaderH + 16;
constexpr int kContentW = kScreenW - kSideW - 44;
constexpr int kContentH = kScreenH - kHeaderH - kFooterH - 28;

SDL_Color severityColor(Severity s) {
    switch (s) {
        case Severity::Low:      return kGreen;
        case Severity::Medium:   return kAmber;
        case Severity::High:     return kRed;
        case Severity::Critical: return {255, 50, 70, 255};
    }
    return kAmber;
}

SDL_Color statusColor(Status s) {
    switch (s) {
        case Status::New:      return kRed;
        case Status::Analyzed: return kAmber;
        case Status::Resolved: return kGreen;
        case Status::Archived: return kTextMuted;
    }
    return kTextSec;
}

const char* filterLabel(int m) {
    switch (m) {
        case 0: return "Ativos";
        case 1: return "Novos";
        case 2: return "Resolvidos";
        case 3: return "Arquivados";
        default: return "Todos";
    }
}
} // namespace

App::~App() {
    shutdown();
}

bool App::init() {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) return false;
    if (TTF_Init() < 0) {
        SDL_Quit();
        return false;
    }

    window_ = SDL_CreateWindow("FNS Doctor",
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               kScreenW, kScreenH, 0);
    if (!window_) return false;

    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer_) return false;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);

    PlFontData stdFont{};
    if (R_SUCCEEDED(plGetSharedFontByType(&stdFont, PlSharedFontType_Standard))) {
        fontTitle_  = TTF_OpenFontRW(SDL_RWFromConstMem(stdFont.address, (int)stdFont.size), 1, 24);
        fontHeader_ = TTF_OpenFontRW(SDL_RWFromConstMem(stdFont.address, (int)stdFont.size), 1, 20);
        fontBody_   = TTF_OpenFontRW(SDL_RWFromConstMem(stdFont.address, (int)stdFont.size), 1, 17);
        fontSmall_  = TTF_OpenFontRW(SDL_RWFromConstMem(stdFont.address, (int)stdFont.size), 1, 14);
        fontMono_   = TTF_OpenFontRW(SDL_RWFromConstMem(stdFont.address, (int)stdFont.size), 1, 14);
    }
    if (!fontBody_) return false;

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad_);
    hidInitializeTouchScreen();

    // Defer SD card scan until after frame 1 renders so the screen never stays black
    initialLoadPending_ = true;
    frameCount_ = 0;

    initialized_ = true;
    return true;
}

void App::shutdown() {
    if (!initialized_) return;
    clearTextCache();
    if (fontTitle_)  { TTF_CloseFont(fontTitle_);  fontTitle_ = nullptr; }
    if (fontHeader_) { TTF_CloseFont(fontHeader_); fontHeader_ = nullptr; }
    if (fontBody_)   { TTF_CloseFont(fontBody_);   fontBody_ = nullptr; }
    if (fontSmall_)  { TTF_CloseFont(fontSmall_);  fontSmall_ = nullptr; }
    if (fontMono_)   { TTF_CloseFont(fontMono_);   fontMono_ = nullptr; }
    if (renderer_)   { SDL_DestroyRenderer(renderer_); renderer_ = nullptr; }
    if (window_)     { SDL_DestroyWindow(window_);     window_ = nullptr; }
    TTF_Quit();
    SDL_Quit();
    initialized_ = false;
}

void App::reloadAll(bool selectNewest) {
    scanEnvironment(env_);
    store_.loadState();
    store_.scan(true);
    store_.buildGroups(collapseRepeats_);
    quarantine_ = listQuarantine();

    if (store_.groups.empty()) {
        selectedGroup_ = 0;
        hasDiag_ = false;
    } else {
        if (selectNewest || selectedGroup_ >= (int)store_.groups.size()) selectedGroup_ = 0;
        selectGroup(selectedGroup_);
    }

    // Default Compare A/B to the two most recent reports if available
    if (compareA_ < 0 || compareA_ >= (int)store_.entries.size()) {
        compareA_ = store_.entries.empty() ? -1 : 0;
    }
    if (compareB_ < 0 || compareB_ >= (int)store_.entries.size()) {
        compareB_ = store_.entries.size() >= 2 ? 1 : -1;
    }
}

void App::selectGroup(int groupIdx) {
    if (store_.groups.empty()) {
        selectedGroup_ = 0;
        hasDiag_ = false;
        return;
    }
    if (groupIdx < 0) groupIdx = 0;
    if (groupIdx >= (int)store_.groups.size()) groupIdx = (int)store_.groups.size() - 1;
    selectedGroup_ = groupIdx;
    diagActionIdx_ = 0;
    diagScroll_ = 0;
    techScroll_ = 0;

    const auto& g = store_.groups[selectedGroup_];
    if (g.primary >= 0 && g.primary < (int)store_.entries.size()) {
        const auto& r = store_.entries[g.primary];
        currentDiag_ = diagnose(r, g.eventCount(), env_);
        hasDiag_ = true;
    } else {
        hasDiag_ = false;
    }
}

const ReportGroup* App::currentGroup() const {
    if (selectedGroup_ < 0 || selectedGroup_ >= (int)store_.groups.size()) return nullptr;
    return &store_.groups[selectedGroup_];
}

const CrashReport* App::currentReport() const {
    const ReportGroup* g = currentGroup();
    if (!g || g->primary < 0 || g->primary >= (int)store_.entries.size()) return nullptr;
    return &store_.entries[g->primary];
}

void App::ensureRawLoaded() {
    const CrashReport* r = currentReport();
    if (!r) { rawKey_.clear(); rawLines_.clear(); return; }
    if (rawKey_ == r->key()) return;
    rawKey_ = r->key();
    std::string raw;
    loadRawText(*r, raw);
    rawLines_ = splitLines(raw);
    if (rawLines_.size() > 1200) {
        rawLines_.resize(1200);
        rawLines_.push_back("... (truncado para visualização; arquivo completo está no cartão SD)");
    }
}

std::vector<int> App::filteredGroups() const {
    std::vector<int> out;
    for (int i = 0; i < (int)store_.groups.size(); ++i) {
        Status st = store_.groupStatus(store_.groups[i]);
        bool keep = true;
        if (filterMode_ == 0) keep = (st != Status::Archived);
        else if (filterMode_ == 1) keep = (st == Status::New);
        else if (filterMode_ == 2) keep = (st == Status::Resolved);
        else if (filterMode_ == 3) keep = (st == Status::Archived);
        if (keep) out.push_back(i);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Rendering primitives
// ---------------------------------------------------------------------------
void App::drawRect(int x, int y, int w, int h, SDL_Color c) {
    if (w <= 0 || h <= 0) return;
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
    SDL_Rect rc{x, y, w, h};
    SDL_RenderFillRect(renderer_, &rc);
}

void App::drawOutline(int x, int y, int w, int h, SDL_Color c, int t) {
    drawRect(x, y, w, t, c);
    drawRect(x, y + h - t, w, t, c);
    drawRect(x, y, t, h, c);
    drawRect(x + w - t, y, t, h, c);
}

void App::clearTextCache() {
    for (auto& kv : textCache_) {
        if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
    }
    textCache_.clear();
}

int App::measureText(TTF_Font* font, const std::string& text) {
    if (!font || text.empty()) return 0;
    int w = 0, h = 0;
    TTF_SizeUTF8(font, text.c_str(), &w, &h);
    return w;
}

void App::drawText(TTF_Font* font, const std::string& text, int x, int y, SDL_Color c, int maxW) {
    if (!font || text.empty()) return;
    std::string shown = text;
    if (maxW > 16 && measureText(font, shown) > maxW) {
        while (shown.size() > 3 && measureText(font, shown + "...") > maxW) {
            // Trim UTF-8 continuation bytes cleanly
            shown.pop_back();
            while (!shown.empty() && ((unsigned char)shown.back() & 0xC0) == 0x80) shown.pop_back();
        }
        shown += "...";
    }

    if (textCache_.size() > 600) clearTextCache();
    std::string cacheKey = strfmt("%p|%02X%02X%02X|", (void*)font, c.r, c.g, c.b) + shown;
    auto it = textCache_.find(cacheKey);
    CachedTex ct;
    if (it != textCache_.end()) {
        ct = it->second;
    } else {
        SDL_Surface* surf = TTF_RenderUTF8_Blended(font, shown.c_str(), c);
        if (!surf) return;
        ct.tex = SDL_CreateTextureFromSurface(renderer_, surf);
        ct.w = surf->w;
        ct.h = surf->h;
        SDL_FreeSurface(surf);
        if (!ct.tex) return;
        textCache_[cacheKey] = ct;
    }
    SDL_Rect dst{x, y, ct.w, ct.h};
    SDL_RenderCopy(renderer_, ct.tex, nullptr, &dst);
}

std::vector<std::string> App::wrapLines(TTF_Font* font, const std::string& text, int maxW) {
    std::vector<std::string> out;
    if (text.empty()) return out;
    for (const auto& para : splitLines(text)) {
        if (para.empty()) { out.push_back(""); continue; }
        std::string line;
        size_t pos = 0;
        while (pos < para.size()) {
            size_t next = para.find(' ', pos);
            std::string word = (next == std::string::npos) ? para.substr(pos) : para.substr(pos, next - pos);
            std::string cand = line.empty() ? word : (line + " " + word);
            if (!line.empty() && measureText(font, cand) > maxW) {
                out.push_back(line);
                line = word;
            } else {
                line = cand;
            }
            if (next == std::string::npos) break;
            pos = next + 1;
        }
        if (!line.empty()) out.push_back(line);
    }
    return out;
}

int App::drawWrapped(TTF_Font* font, const std::string& text, int x, int y, int maxW, int lineH, SDL_Color c, int maxLines) {
    auto lines = wrapLines(font, text, maxW);
    int drawn = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (maxLines > 0 && drawn >= maxLines) break;
        std::string l = lines[i];
        if (maxLines > 0 && drawn == maxLines - 1 && i + 1 < lines.size()) l += "...";
        drawText(font, l, x, y + drawn * lineH, c, maxW);
        ++drawn;
    }
    return drawn * lineH;
}

void App::drawBadge(int x, int y, const std::string& text, SDL_Color bg, SDL_Color fg, int* outW) {
    int tw = measureText(fontSmall_, text);
    int w = tw + 16;
    drawRect(x, y, w, 24, bg);
    drawText(fontSmall_, text, x + 8, y + 3, fg);
    if (outW) *outW = w;
}

void App::addHit(int x, int y, int w, int h, std::function<void()> cb) {
    hits_.push_back({SDL_Rect{x, y, w, h}, std::move(cb)});
}

void App::openConfirm(const std::string& title, const std::string& body, bool needsReboot, bool danger, std::function<void()> cb) {
    modal_.open = true;
    modal_.title = title;
    modal_.body = body;
    modal_.needsReboot = needsReboot;
    modal_.danger = danger;
    modal_.confirmLabel = danger ? "Confirmar ação" : "Executar";
    modal_.onConfirm = std::move(cb);
}

void App::showToast(const std::string& msg, bool isError, int ms) {
    toastMsg_ = msg;
    toastError_ = isError;
    toastUntilMs_ = SDL_GetTicks64() + (uint64_t)ms;
}

void App::cycleSelectedStatus() {
    const ReportGroup* g = currentGroup();
    if (!g) return;
    Status cur = store_.groupStatus(*g);
    Status next = Status::Analyzed;
    if (cur == Status::New) next = Status::Analyzed;
    else if (cur == Status::Analyzed) next = Status::Resolved;
    else if (cur == Status::Resolved) next = Status::New;
    else return;
    store_.setGroupStatus(*g, next);
    showToast("Status atualizado para: " + std::string(statusLabel(next)));
}

void App::exportSelected() {
    const CrashReport* r = currentReport();
    const ReportGroup* g = currentGroup();
    if (!r || !g || !hasDiag_) {
        showToast("Nenhum crash selecionado para exportar.", true);
        return;
    }
    std::string outPath;
    if (exportSummary(*r, currentDiag_, env_, g->eventCount(), outPath)) {
        showToast("Resumo salvo em " + displayPath(outPath), false, 5000);
    } else {
        showToast("Erro ao salvar resumo no cartão SD.", true);
    }
}

// ---------------------------------------------------------------------------
// Chrome: Header, Sidebar, Footer, Modal, Toast
// ---------------------------------------------------------------------------
void App::renderHeader() {
    drawRect(0, 0, kScreenW, kHeaderH, kBgHeader);
    drawRect(0, kHeaderH - 2, kScreenW, 2, kDivider);

    // Logo cross badge
    drawRect(18, 14, 34, 34, kAccent);
    drawRect(31, 20, 8, 22, kDarkText);
    drawRect(24, 27, 22, 8, kDarkText);

    drawText(fontTitle_, "FNS Doctor", 64, 15, kText);
    drawText(fontSmall_, strfmt("v%s", kVersion), 210, 23, kAccent);

    // Right-side environment summary
    std::string sysInfo = strfmt("HOS %s  |  AMS %s  |  %s  |  %zu crashes",
                                 env_.hosVersion.c_str(),
                                 env_.amsVersion.c_str(),
                                 env_.emummc ? "emuMMC" : "sysMMC",
                                 store_.entries.size());
    int sw = measureText(fontSmall_, sysInfo);
    drawText(fontSmall_, sysInfo, kScreenW - sw - 22, 22, kTextSec);
}

void App::renderSidebar() {
    drawRect(0, kHeaderH, kSideW, kScreenH - kHeaderH - kFooterH, kBgSide);
    drawRect(kSideW - 1, kHeaderH, 1, kScreenH - kHeaderH - kFooterH, kDivider);

    static const char* kTabs[] = {
        "Último Crash",
        "Linha do Tempo",
        "Detalhes Técnicos",
        "Comparar Crashes",
        "Ferramentas"
    };

    int y = kHeaderH + 20;
    for (int i = 0; i < (int)Tab::Count; ++i) {
        bool active = ((int)activeTab_ == i);
        if (active) {
            drawRect(12, y, kSideW - 24, 52, kBgCardHi);
            drawRect(12, y, 5, 52, kAccent);
        }
        drawText(fontHeader_, kTabs[i], 30, y + 14, active ? kAccent : kText);

        // Unread badge on Timeline
        if (i == (int)Tab::Timeline) {
            int newCount = 0;
            for (const auto& g : store_.groups) if (store_.groupStatus(g) == Status::New) ++newCount;
            if (newCount > 0) {
                drawBadge(kSideW - 56, y + 14, strfmt("%d", newCount), kRed, kText);
            }
        }
        addHit(12, y, kSideW - 24, 52, [this, i]() {
            activeTab_ = (Tab)i;
            if (activeTab_ == Tab::Technical) ensureRawLoaded();
        });
        y += 62;
    }

    // Compact SD/Signatures status at bottom of sidebar
    int by = kScreenH - kFooterH - 94;
    drawRect(14, by, kSideW - 28, 78, kBgCardDark);
    drawText(fontSmall_, "Base de regras (JSON):", 24, by + 10, kTextMuted);
    drawText(fontSmall_,
             signatures().loaded ? strfmt("OK (%zu regras)", signatures().rules.size()) : "Padrão interno",
             24, by + 30, signatures().loaded ? kGreen : kAmber);
    drawText(fontSmall_, strfmt("Quarentena: %zu item(s)", quarantine_.size()), 24, by + 52, kTextSec);
}

void App::renderFooter() {
    int y = kScreenH - kFooterH;
    drawRect(0, y, kScreenW, kFooterH, kBgHeader);
    drawRect(0, y, kScreenW, 1, kDivider);

    std::string hints;
    switch (activeTab_) {
        case Tab::Diagnosis:
            hints = "[L/R] Abas   [A] Executar ação   [Y] Mudar status   [X] Exportar suporte   [ZR] Detalhes técnicos   [-] Atualizar   [+] Sair";
            break;
        case Tab::Timeline:
            hints = "[L/R] Abas   [A] Abrir diagnóstico   [Y] Agrupar   [X] Filtro   [ZL] Marcar A/B   [-] Arquivar   [+] Sair";
            break;
        case Tab::Technical:
            hints = "[L/R] Abas   [Y] Alternar Resumo / Raw Log   [D-Pad] Rolar   [X] Exportar   [+] Sair";
            break;
        case Tab::Compare:
            hints = "[L/R] Abas   [Y] Trocar A/B   [D-Pad] Rolar   [+] Sair";
            break;
        case Tab::Tools:
            hints = "[L/R] Abas   [ZL/ZR] Seção   [A] Executar/Alternar   [X] Remover   [-] Recarregar   [+] Sair";
            break;
        default: break;
    }
    drawText(fontSmall_, hints, 22, y + 18, kTextSec, kScreenW - 44);
}

void App::renderModal() {
    if (!modal_.open) return;
    drawRect(0, 0, kScreenW, kScreenH, {0, 0, 0, 175});
    int mw = 640, mh = modal_.needsReboot ? 310 : 260;
    int mx = (kScreenW - mw) / 2, my = (kScreenH - mh) / 2;

    drawRect(mx, my, mw, mh, kBgCard);
    drawOutline(mx, my, mw, mh, modal_.danger ? kRed : kAccent, 3);

    drawText(fontTitle_, modal_.title, mx + 26, my + 22, kText, mw - 52);
    drawRect(mx + 24, my + 60, mw - 48, 1, kDivider);

    int cy = my + 74;
    cy += drawWrapped(fontBody_, modal_.body, mx + 26, cy, mw - 52, 24, kTextSec, 4);

    if (modal_.needsReboot) {
        drawRect(mx + 26, cy + 12, mw - 52, 42, {80, 52, 20, 255});
        drawOutline(mx + 26, cy + 12, mw - 52, 42, kAmber, 1);
        drawText(fontSmall_, "AVISO: Será necessário reiniciar o console para esta alteração surtir efeito.",
                 mx + 38, cy + 24, kAmber, mw - 76);
    }

    int by = my + mh - 64;
    // Cancel button
    drawRect(mx + 26, by, 260, 44, kBgCardDark);
    drawOutline(mx + 26, by, 260, 44, kDivider, 2);
    drawText(fontBody_, "[B] Cancelar", mx + 92, by + 11, kText);
    addHit(mx + 26, by, 260, 44, [this]() { modal_.open = false; });

    // Confirm button
    SDL_Color cbg = modal_.danger ? kRed : kAccent;
    drawRect(mx + mw - 286, by, 260, 44, cbg);
    drawText(fontBody_, "[A] " + modal_.confirmLabel, mx + mw - 256, by + 11, modal_.danger ? kText : kDarkText);
    addHit(mx + mw - 286, by, 260, 44, [this]() {
        auto cb = modal_.onConfirm;
        modal_.open = false;
        if (cb) cb();
    });
}

void App::renderToast() {
    if (toastMsg_.empty() || SDL_GetTicks64() > toastUntilMs_) return;
    int tw = std::min(measureText(fontBody_, toastMsg_) + 40, kScreenW - 80);
    int x = kScreenW - tw - 24;
    int y = kScreenH - kFooterH - 60;
    drawRect(x, y, tw, 44, toastError_ ? SDL_Color{150, 35, 40, 245} : SDL_Color{22, 92, 82, 245});
    drawOutline(x, y, tw, 44, toastError_ ? kRed : kAccent, 2);
    drawText(fontBody_, toastMsg_, x + 18, y + 11, kText, tw - 36);
}

// ---------------------------------------------------------------------------
// Tab 1: Último Crash / Diagnóstico
// ---------------------------------------------------------------------------
void App::renderDiagnosisTab() {
    const CrashReport* r = currentReport();
    const ReportGroup* g = currentGroup();

    if (!r || !g || !hasDiag_) {
        drawRect(kContentX, kContentY + 40, kContentW, 220, kBgCard);
        drawOutline(kContentX, kContentY + 40, kContentW, 220, kGreen, 2);
        drawText(fontTitle_, "Nenhum relatório de crash encontrado!", kContentX + 30, kContentY + 75, kGreen);
        drawWrapped(fontBody_,
                    "Seu cartão SD não possui relatórios recentes em /atmosphere/crash_reports/, /atmosphere/fatal_errors/ ou /atmosphere/erpt_reports/. "
                    "Quando o console sofrer um travamento, abra o FNS Doctor para receber o diagnóstico automático.",
                    kContentX + 30, kContentY + 120, kContentW - 60, 26, kTextSec);
        return;
    }

    int x = kContentX;
    int y = kContentY;
    int w = kContentW;

    // Top summary card
    SDL_Color sevCol = severityColor(currentDiag_.severity);
    drawRect(x, y, w, 150, kBgCard);
    drawRect(x, y, 6, 150, sevCol);

    // Badges row
    int bx = x + 20;
    int bw = 0;
    drawBadge(bx, y + 14, sourceLabel(r->source), kBgCardDark, kAccentBlue, &bw); bx += bw + 8;
    drawBadge(bx, y + 14, targetLabel(currentDiag_.target), kBgCardDark, kAccent, &bw); bx += bw + 8;
    Status st = store_.groupStatus(*g);
    drawBadge(bx, y + 14, statusLabel(st), statusColor(st), (st == Status::Archived || st == Status::New) ? kText : kDarkText, &bw); bx += bw + 8;
    if (g->eventCount() > 1) {
        drawBadge(bx, y + 14, strfmt("Repetido %dx", g->eventCount()), kRed, kText, &bw); bx += bw + 8;
    }
    if (selectedGroup_ == 0) {
        drawBadge(bx, y + 14, "MAIS RECENTE", kAccent, kDarkText, &bw); bx += bw + 8;
    }

    std::string dateStr = formatDateTime(r->timestamp) + " (" + formatAgo(r->timestamp) + ")";
    int dw = measureText(fontSmall_, dateStr);
    drawText(fontSmall_, dateStr, x + w - dw - 18, y + 18, kTextSec);

    // Headline + Cause
    drawText(fontTitle_, currentDiag_.headline, x + 20, y + 48, kText, w - 40);
    drawText(fontBody_, "Causa provável: " + currentDiag_.cause, x + 20, y + 84, sevCol, w - 40);

    // Key metadata strip
    std::string meta = strfmt("Erro: %s (%s)   |   Alvo: %s (%s)   |   Confiança: %d%%",
                              r->errorCode.empty() ? "Exceção CPU" : r->errorCode.c_str(),
                              !currentDiag_.error.name.empty() ? currentDiag_.error.name.c_str() : r->exceptionType.c_str(),
                              currentDiag_.targetName.c_str(),
                              r->hasProgramId ? hex16(r->programId).c_str() : "-",
                              currentDiag_.confidence);
    drawText(fontSmall_, meta, x + 20, y + 118, kTextSec, w - 40);

    y += 164;

    // Two-column layout: Left = Explanation + Suspect + Recent changes; Right = Prioritized Actions
    int leftW = 540;
    int rightX = x + leftW + 18;
    int rightW = w - leftW - 18;
    int panelH = kContentH - 164;

    // Left panel
    drawRect(x, y, leftW, panelH, kBgCard);
    int ly = y + 14;
    drawText(fontHeader_, "O que aconteceu", x + 18, ly, kAccent); ly += 30;
    ly += drawWrapped(fontBody_, currentDiag_.explanation, x + 18, ly, leftW - 36, 22, kText, 5) + 12;

    drawRect(x + 18, ly, leftW - 36, 1, kDivider); ly += 10;
    drawText(fontHeader_, "Módulo suspeito", x + 18, ly, kAccentBlue); ly += 28;
    ly += drawWrapped(fontSmall_, currentDiag_.suspect.summary, x + 18, ly, leftW - 36, 20, kTextSec, 3) + 10;

    if (!currentDiag_.recentChanges.empty() && ly < y + panelH - 70) {
        drawRect(x + 18, ly, leftW - 36, 1, kDivider); ly += 10;
        drawText(fontSmall_, "Alterações recentes no SD:", x + 18, ly, kAmber); ly += 22;
        for (size_t i = 0; i < currentDiag_.recentChanges.size() && ly < y + panelH - 22; ++i) {
            drawText(fontSmall_, "• " + currentDiag_.recentChanges[i], x + 22, ly, kTextSec, leftW - 40);
            ly += 20;
        }
    } else if (!currentDiag_.notes.empty() && ly < y + panelH - 50) {
        drawRect(x + 18, ly, leftW - 36, 1, kDivider); ly += 10;
        for (size_t i = 0; i < currentDiag_.notes.size() && ly < y + panelH - 22; ++i) {
            ly += drawWrapped(fontSmall_, "• " + currentDiag_.notes[i], x + 18, ly, leftW - 36, 19, kAmber, 2) + 4;
        }
    }

    // Right panel: Prioritized Actions + Quick buttons
    drawRect(rightX, y, rightW, panelH, kBgCard);
    int ry = y + 14;
    drawText(fontHeader_, "Ações recomendadas (mais segura primeiro)", rightX + 16, ry, kAccent, rightW - 32);
    ry += 34;

    if (diagActionIdx_ >= (int)currentDiag_.actions.size()) diagActionIdx_ = std::max(0, (int)currentDiag_.actions.size() - 1);

    for (size_t i = 0; i < currentDiag_.actions.size() && ry + 64 < y + panelH - 56; ++i) {
        const auto& act = currentDiag_.actions[i];
        bool sel = ((int)i == diagActionIdx_);
        int ch = 64;
        drawRect(rightX + 14, ry, rightW - 28, ch, sel ? kBgCardHi : kBgCardDark);
        if (sel) drawOutline(rightX + 14, ry, rightW - 28, ch, kAccent, 2);

        std::string prefix = act.executable() ? "[AÇÃO] " : "[DICA] ";
        drawText(fontBody_, prefix + act.label, rightX + 24, ry + 8, act.executable() ? kAccent : kText, rightW - 48);
        drawText(fontSmall_, act.detail.empty() ? (act.needsReboot ? "Requer reinício após aplicar" : "Toque ou pressione A") : act.detail,
                 rightX + 24, ry + 34, kTextSec, rightW - 48);

        int idx = (int)i;
        addHit(rightX + 14, ry, rightW - 28, ch, [this, idx]() {
            diagActionIdx_ = idx;
            const auto& a = currentDiag_.actions[idx];
            if (a.executable()) {
                openConfirm(a.label, a.detail.empty() ? "Deseja executar esta correção agora?" : a.detail,
                            a.needsReboot, false, [this, a]() {
                                ActionResult res = executeAction(a);
                                showToast(res.message, !res.ok, 5000);
                                reloadAll(false);
                            });
            } else {
                showToast(a.detail.empty() ? a.label : a.detail, false, 4500);
            }
        });
        ry += ch + 8;
    }

    // Bottom quick action buttons inside right panel
    int qy = y + panelH - 48;
    int halfW = (rightW - 38) / 2;
    drawRect(rightX + 14, qy, halfW, 36, kBgCardDark);
    drawOutline(rightX + 14, qy, halfW, 36, kAccentBlue, 1);
    drawText(fontSmall_, "[X] Exportar suporte", rightX + 28, qy + 9, kAccentBlue);
    addHit(rightX + 14, qy, halfW, 36, [this]() { exportSelected(); });

    drawRect(rightX + 24 + halfW, qy, halfW, 36, kBgCardDark);
    drawOutline(rightX + 24 + halfW, qy, halfW, 36, kGreen, 1);
    drawText(fontSmall_, "[Y] Mudar status", rightX + 42 + halfW, qy + 9, kGreen);
    addHit(rightX + 24 + halfW, qy, halfW, 36, [this]() { cycleSelectedStatus(); });
}

// ---------------------------------------------------------------------------
// Tab 2: Linha do Tempo
// ---------------------------------------------------------------------------
void App::renderTimelineTab() {
    auto list = filteredGroups();
    int x = kContentX, y = kContentY, w = kContentW;

    // Toolbar
    drawRect(x, y, w, 44, kBgCard);
    drawText(fontHeader_, strfmt("Linha do Tempo (%zu)", list.size()), x + 16, y + 10, kText);

    std::string fTxt = strfmt("[X] Filtro: %s", filterLabel(filterMode_));
    int fw = measureText(fontSmall_, fTxt) + 22;
    drawRect(x + w - fw - 180, y + 8, fw, 28, kBgCardDark);
    drawText(fontSmall_, fTxt, x + w - fw - 170, y + 13, kAccent);
    addHit(x + w - fw - 180, y + 8, fw, 28, [this]() {
        filterMode_ = (filterMode_ + 1) % 5;
        timelineCursor_ = 0; timelineScroll_ = 0;
    });

    std::string gTxt = collapseRepeats_ ? "[Y] Agrupado: SIM" : "[Y] Agrupado: NÃO";
    drawRect(x + w - 170, y + 8, 158, 28, kBgCardDark);
    drawText(fontSmall_, gTxt, x + w - 160, y + 13, collapseRepeats_ ? kGreen : kTextSec);
    addHit(x + w - 170, y + 8, 158, 28, [this]() {
        collapseRepeats_ = !collapseRepeats_;
        store_.buildGroups(collapseRepeats_);
        timelineCursor_ = 0; timelineScroll_ = 0;
        selectGroup(0);
    });

    y += 54;
    int listH = kContentH - 54;
    if (list.empty()) {
        drawRect(x, y, w, 120, kBgCard);
        drawText(fontBody_, "Nenhum relatório corresponde ao filtro atual.", x + 24, y + 48, kTextSec);
        return;
    }

    if (timelineCursor_ >= (int)list.size()) timelineCursor_ = (int)list.size() - 1;
    if (timelineCursor_ < 0) timelineCursor_ = 0;
    const int rowH = 68;
    int visible = listH / (rowH + 6);
    if (visible < 1) visible = 1;
    if (timelineCursor_ < timelineScroll_) timelineScroll_ = timelineCursor_;
    if (timelineCursor_ >= timelineScroll_ + visible) timelineScroll_ = timelineCursor_ - visible + 1;

    for (int vi = 0; vi < visible && timelineScroll_ + vi < (int)list.size(); ++vi) {
        int idxInList = timelineScroll_ + vi;
        int gIdx = list[idxInList];
        const auto& g = store_.groups[gIdx];
        const auto& r = store_.entries[g.primary];
        bool sel = (idxInList == timelineCursor_);

        int ry = y + vi * (rowH + 6);
        drawRect(x, ry, w, rowH, sel ? kBgCardHi : kBgCard);
        if (sel) drawOutline(x, ry, w, rowH, kAccent, 2);

        Status st = store_.groupStatus(g);
        drawRect(x, ry, 5, rowH, statusColor(st));

        // Left: Title & error code
        std::string name = titleDisplay(r.programId, r.processName);
        drawText(fontHeader_, name, x + 18, ry + 8, kText, 520);
        std::string sub = strfmt("%s  •  %s  •  %s",
                                 formatDateTime(r.timestamp).c_str(),
                                 r.errorCode.empty() ? (r.exceptionType.empty() ? "Sem código" : r.exceptionType.c_str()) : r.errorCode.c_str(),
                                 r.hasProgramId ? hex16(r.programId).c_str() : r.fileName.c_str());
        drawText(fontSmall_, sub, x + 18, ry + 38, kTextSec, 650);

        // Right badges: Compare A/B, Repeat count, Source, Status
        int rx = x + w - 14;
        auto pushRightBadge = [&](const std::string& txt, SDL_Color bg, SDL_Color fg) {
            int bw = measureText(fontSmall_, txt) + 16;
            rx -= bw;
            drawBadge(rx, ry + 22, txt, bg, fg);
            rx -= 8;
        };
        pushRightBadge(statusLabel(st), statusColor(st), (st == Status::New || st == Status::Archived) ? kText : kDarkText);
        pushRightBadge(sourceLabel(r.source), kBgCardDark, kAccentBlue);
        if (g.eventCount() > 1) pushRightBadge(strfmt("x%d", g.eventCount()), kRed, kText);
        if (compareA_ == g.primary) pushRightBadge("COMP A", kAccent, kDarkText);
        else if (compareB_ == g.primary) pushRightBadge("COMP B", kAmber, kDarkText);

        addHit(x, ry, w, rowH, [this, idxInList, gIdx]() {
            timelineCursor_ = idxInList;
            selectGroup(gIdx);
            activeTab_ = Tab::Diagnosis;
        });
    }
}

// ---------------------------------------------------------------------------
// Tab 3: Detalhes Técnicos / Raw Log
// ---------------------------------------------------------------------------
void App::renderTechnicalTab() {
    const CrashReport* r = currentReport();
    int x = kContentX, y = kContentY, w = kContentW;

    // Sub-tab bar
    drawRect(x, y, w, 44, kBgCard);
    bool isSum = (techSub_ == TechSubTab::Summary);
    drawRect(x + 8, y + 6, 220, 32, isSum ? kAccent : kBgCardDark);
    drawText(fontBody_, "Registradores & Stack", x + 22, y + 11, isSum ? kDarkText : kText);
    addHit(x + 8, y + 6, 220, 32, [this]() { techSub_ = TechSubTab::Summary; techScroll_ = 0; });

    drawRect(x + 236, y + 6, 200, 32, !isSum ? kAccent : kBgCardDark);
    drawText(fontBody_, "Raw Log / Hex", x + 266, y + 11, !isSum ? kDarkText : kText);
    addHit(x + 236, y + 6, 200, 32, [this]() { techSub_ = TechSubTab::RawLog; techScroll_ = 0; ensureRawLoaded(); });

    if (r) {
        drawText(fontSmall_, displayPath(r->path), x + 455, y + 14, kTextSec, w - 470);
    }

    y += 54;
    int h = kContentH - 54;
    drawRect(x, y, w, h, kBgCardDark);

    if (!r) {
        drawText(fontBody_, "Nenhum relatório selecionado.", x + 24, y + 30, kTextSec);
        return;
    }

    std::vector<std::string> lines;
    if (techSub_ == TechSubTab::Summary) {
        lines.push_back("=== IDENTIFICAÇÃO ===");
        lines.push_back("Arquivo:    " + displayPath(r->path) + " (" + formatSize(r->fileSize) + ")");
        lines.push_back("Formato:    " + (r->formatVersion.empty() ? std::string(sourceLabel(r->source)) : r->formatVersion));
        lines.push_back("Title ID:   " + (r->hasProgramId ? hex16(r->programId) : "-"));
        lines.push_back("Processo:   " + (r->processName.empty() ? "-" : r->processName));
        lines.push_back("Resultado:  " + (r->hasResult ? strfmt("%s (0x%08X | Mod %u / Desc %u)", r->errorCode.c_str(), r->result, resultModule(r->result), resultDescription(r->result)) : "-"));
        lines.push_back("Exceção:    " + (r->exceptionType.empty() ? "-" : r->exceptionType));
        if (!r->exceptionDetail.empty()) lines.push_back("Detalhe:    " + replaceAll(r->exceptionDetail, "\n", " | "));
        if (r->pc.valid) lines.push_back("PC:         " + r->pc.raw);
        if (r->lr.valid) lines.push_back("LR:         " + r->lr.raw);
        if (r->sp.valid) lines.push_back("SP:         " + r->sp.raw);

        if (!r->stackTrace.empty()) {
            lines.push_back("");
            lines.push_back("=== STACK TRACE ===");
            for (size_t i = 0; i < r->stackTrace.size(); ++i) {
                lines.push_back(strfmt("  #%02zu  %s", i, r->stackTrace[i].raw.c_str()));
            }
        }
        if (!r->modules.empty()) {
            lines.push_back("");
            lines.push_back("=== MÓDULOS CARREGADOS ===");
            for (const auto& m : r->modules) {
                lines.push_back(strfmt("  %016lX - %016lX  %s  %s",
                                       (unsigned long)m.start, (unsigned long)m.end,
                                       m.name.empty() ? "(sem nome)" : m.name.c_str(),
                                       m.buildId.empty() ? "" : ("[" + m.buildId.substr(0, 16) + "]").c_str()));
            }
        }
        if (!r->registers.empty()) {
            lines.push_back("");
            lines.push_back("=== REGISTRADORES ===");
            for (const auto& kv : r->registers) lines.push_back(strfmt("  %-10s %s", kv.key.c_str(), kv.value.c_str()));
        }
        if (!r->fields.empty()) {
            lines.push_back("");
            lines.push_back("=== CAMPOS ADICIONAIS ===");
            for (const auto& kv : r->fields) lines.push_back("  " + kv.key + ": " + kv.value);
        }
    } else {
        ensureRawLoaded();
        lines = rawLines_;
    }

    int lineH = 21;
    int maxVis = (h - 24) / lineH;
    int maxScroll = std::max(0, (int)lines.size() - maxVis);
    if (techScroll_ > maxScroll) techScroll_ = maxScroll;
    if (techScroll_ < 0) techScroll_ = 0;

    for (int i = 0; i < maxVis && techScroll_ + i < (int)lines.size(); ++i) {
        const std::string& l = lines[techScroll_ + i];
        SDL_Color lc = startsWith(l, "===") ? kAccent : kText;
        drawText(fontMono_, l, x + 16, y + 12 + i * lineH, lc, w - 36);
    }

    // Scroll indicator
    if ((int)lines.size() > maxVis) {
        int barH = std::max(28, (h - 20) * maxVis / (int)lines.size());
        int barY = y + 10 + (h - 20 - barH) * techScroll_ / std::max(1, maxScroll);
        drawRect(x + w - 10, barY, 6, barH, kAccent);
    }
}

// ---------------------------------------------------------------------------
// Tab 4: Comparar Crashes
// ---------------------------------------------------------------------------
void App::renderCompareTab() {
    int x = kContentX, y = kContentY, w = kContentW;
    drawRect(x, y, w, 44, kBgCard);
    drawText(fontHeader_, "Comparação entre Dois Crashes (A vs B)", x + 16, y + 10, kText);
    drawText(fontSmall_, "Na Linha do Tempo, pressione [ZL] para marcar A ou B", x + w - 410, y + 14, kTextSec);

    y += 54;
    if (compareA_ < 0 || compareB_ < 0 || compareA_ >= (int)store_.entries.size() || compareB_ >= (int)store_.entries.size()) {
        drawRect(x, y, w, 140, kBgCard);
        drawText(fontBody_, "São necessários pelo menos 2 relatórios de crash para comparar.", x + 24, y + 54, kTextSec);
        return;
    }

    const auto& a = store_.entries[compareA_];
    const auto& b = store_.entries[compareB_];
    Diagnosis da = diagnose(a, 1, env_);
    Diagnosis db = diagnose(b, 1, env_);
    auto rows = compareReports(a, da, b, db);

    std::vector<std::string> onlyA, onlyB;
    compareModules(a, b, onlyA, onlyB);

    // Table header
    int col0 = 180;
    int colW = (w - col0 - 20) / 2;
    drawRect(x, y, w, 34, kBgCardHi);
    drawText(fontSmall_, "Campo", x + 12, y + 8, kTextSec);
    drawText(fontSmall_, "Crash A (mais recente)", x + col0, y + 8, kAccent, colW - 10);
    drawText(fontSmall_, "Crash B (comparado)", x + col0 + colW + 10, y + 8, kAmber, colW - 10);
    y += 38;

    int rowH = 30;
    int availH = kContentH - 54 - 38 - 96;
    int maxVis = std::max(1, availH / rowH);
    int maxScr = std::max(0, (int)rows.size() - maxVis);
    if (compareScroll_ > maxScr) compareScroll_ = maxScr;
    if (compareScroll_ < 0) compareScroll_ = 0;

    for (int i = 0; i < maxVis && compareScroll_ + i < (int)rows.size(); ++i) {
        const auto& rw = rows[compareScroll_ + i];
        int ry = y + i * rowH;
        drawRect(x, ry, w, rowH - 2, rw.differs ? SDL_Color{62, 54, 42, 255} : kBgCard);
        drawText(fontSmall_, rw.label, x + 12, ry + 6, rw.differs ? kAmber : kTextSec, col0 - 18);
        drawText(fontSmall_, rw.a, x + col0, ry + 6, kText, colW - 10);
        drawText(fontSmall_, rw.b, x + col0 + colW + 10, ry + 6, kText, colW - 10);
    }

    // Module diff summary at bottom
    int my = kContentY + kContentH - 86;
    drawRect(x, my, w, 86, kBgCard);
    drawText(fontSmall_, "Diferença de módulos carregados:", x + 14, my + 8, kAccentBlue);
    std::string sA = "Apenas em A: ";
    if (onlyA.empty()) sA += "(nenhum)";
    else for (size_t i = 0; i < onlyA.size(); ++i) sA += (i ? ", " : "") + onlyA[i];
    std::string sB = "Apenas em B: ";
    if (onlyB.empty()) sB += "(nenhum)";
    else for (size_t i = 0; i < onlyB.size(); ++i) sB += (i ? ", " : "") + onlyB[i];
    drawText(fontSmall_, sA, x + 14, my + 34, kAccent, w - 28);
    drawText(fontSmall_, sB, x + 14, my + 58, kAmber, w - 28);
}

// ---------------------------------------------------------------------------
// Tab 5: Ferramentas & Quarentena
// ---------------------------------------------------------------------------
void App::renderToolsTab() {
    int x = kContentX, y = kContentY, w = kContentW;
    static const char* kSecs[] = {"Sysmodules", "Overlays (.ovl)", "Quarentena", "Limpeza & Regras"};

    // Section tabs
    drawRect(x, y, w, 44, kBgCard);
    int sx = x + 8;
    for (int i = 0; i < (int)ToolsSection::Count; ++i) {
        bool act = ((int)toolsSec_ == i);
        int bw = measureText(fontBody_, kSecs[i]) + 28;
        drawRect(sx, y + 6, bw, 32, act ? kAccent : kBgCardDark);
        drawText(fontBody_, kSecs[i], sx + 14, y + 11, act ? kDarkText : kText);
        addHit(sx, y + 6, bw, 32, [this, i]() {
            toolsSec_ = (ToolsSection)i;
            toolsCursor_ = 0; toolsScroll_ = 0;
        });
        sx += bw + 8;
    }

    y += 54;
    int h = kContentH - 54;
    const int rowH = 56;
    int vis = std::max(1, h / (rowH + 6));

    if (toolsSec_ == ToolsSection::Sysmodules) {
        std::vector<const ContentEntry*> syms;
        for (const auto& c : env_.contents) if (c.isSysmodule()) syms.push_back(&c);
        if (syms.empty()) {
            drawRect(x, y, w, 100, kBgCard);
            drawText(fontBody_, "Nenhum sysmodule encontrado em /atmosphere/contents/.", x + 22, y + 38, kTextSec);
            return;
        }
        if (toolsCursor_ >= (int)syms.size()) toolsCursor_ = (int)syms.size() - 1;
        if (toolsCursor_ < toolsScroll_) toolsScroll_ = toolsCursor_;
        if (toolsCursor_ >= toolsScroll_ + vis) toolsScroll_ = toolsCursor_ - vis + 1;

        for (int i = 0; i < vis && toolsScroll_ + i < (int)syms.size(); ++i) {
            int idx = toolsScroll_ + i;
            const auto* c = syms[idx];
            bool sel = (idx == toolsCursor_);
            int ry = y + i * (rowH + 6);
            drawRect(x, ry, w, rowH, sel ? kBgCardHi : kBgCard);
            if (sel) drawOutline(x, ry, w, rowH, kAccent, 2);

            drawText(fontBody_, c->name, x + 16, ry + 8, kText, 560);
            drawText(fontSmall_, hex16(c->tid) + "  •  " + displayPath(c->path), x + 16, ry + 32, kTextSec, 680);

            std::string badge = c->boot2 ? "ATIVO (boot2)" : (c->disabledByUs ? "DESATIVADO" : "INATIVO");
            SDL_Color bc = c->boot2 ? kGreen : (c->disabledByUs ? kAmber : kTextMuted);
            drawBadge(x + w - 150, ry + 16, badge, bc, c->boot2 ? kDarkText : kText);

            uint64_t tid = c->tid;
            bool enable = !c->boot2;
            std::string nm = c->name;
            addHit(x, ry, w, rowH, [this, idx, tid, enable, nm]() {
                toolsCursor_ = idx;
                openConfirm(enable ? ("Ativar " + nm) : ("Desativar " + nm),
                            enable ? "Isso reativará o boot2.flag deste sysmodule." : "Isso renomeará o boot2.flag para impedir o carregamento no boot.",
                            true, !enable, [this, tid, enable]() {
                                auto r = setSysmoduleBoot(tid, enable);
                                showToast(r.message, !r.ok, 4500);
                                reloadAll(false);
                            });
            });
        }
    } else if (toolsSec_ == ToolsSection::Overlays) {
        if (env_.overlays.empty()) {
            drawRect(x, y, w, 100, kBgCard);
            drawText(fontBody_, "Nenhum overlay (.ovl) encontrado em /switch/.overlays/.", x + 22, y + 38, kTextSec);
            return;
        }
        if (toolsCursor_ >= (int)env_.overlays.size()) toolsCursor_ = (int)env_.overlays.size() - 1;
        if (toolsCursor_ < toolsScroll_) toolsScroll_ = toolsCursor_;
        if (toolsCursor_ >= toolsScroll_ + vis) toolsScroll_ = toolsCursor_ - vis + 1;

        for (int i = 0; i < vis && toolsScroll_ + i < (int)env_.overlays.size(); ++i) {
            int idx = toolsScroll_ + i;
            const auto& o = env_.overlays[idx];
            bool sel = (idx == toolsCursor_);
            int ry = y + i * (rowH + 6);
            drawRect(x, ry, w, rowH, sel ? kBgCardHi : kBgCard);
            if (sel) drawOutline(x, ry, w, rowH, kAccent, 2);

            drawText(fontBody_, o.name, x + 16, ry + 8, kText, 560);
            drawText(fontSmall_, formatSize(o.size) + "  •  Atualizado em " + formatDateTime(o.mtime), x + 16, ry + 32, kTextSec);
            drawBadge(x + w - 165, ry + 16, "[A] Quarentenar", kBgCardDark, kAmber);

            std::string p = o.path, nm = o.name;
            addHit(x, ry, w, rowH, [this, idx, p, nm]() {
                toolsCursor_ = idx;
                openConfirm("Quarentenar " + nm, "Mover " + displayPath(p) + " para a quarentena do FNS Doctor?",
                            true, false, [this, p, nm]() {
                                auto r = quarantinePath(p, "Overlay " + nm);
                                showToast(r.message, !r.ok, 4500);
                                reloadAll(false);
                            });
            });
        }
    } else if (toolsSec_ == ToolsSection::Quarantine) {
        if (quarantine_.empty()) {
            drawRect(x, y, w, 100, kBgCard);
            drawText(fontBody_, "A quarentena está vazia. Itens movidos por ações seguras aparecem aqui para restauração.", x + 22, y + 38, kTextSec);
            return;
        }
        if (toolsCursor_ >= (int)quarantine_.size()) toolsCursor_ = (int)quarantine_.size() - 1;
        if (toolsCursor_ < toolsScroll_) toolsScroll_ = toolsCursor_;
        if (toolsCursor_ >= toolsScroll_ + vis) toolsScroll_ = toolsCursor_ - vis + 1;

        for (int i = 0; i < vis && toolsScroll_ + i < (int)quarantine_.size(); ++i) {
            int idx = toolsScroll_ + i;
            const auto& q = quarantine_[idx];
            bool sel = (idx == toolsCursor_);
            int ry = y + i * (rowH + 6);
            drawRect(x, ry, w, rowH, sel ? kBgCardHi : kBgCard);
            if (sel) drawOutline(x, ry, w, rowH, kAccent, 2);

            drawText(fontBody_, displayPath(q.original), x + 16, ry + 8, kText, 640);
            drawText(fontSmall_, q.reason + "  •  " + formatDateTime(q.date), x + 16, ry + 32, kTextSec, 640);
            drawBadge(x + w - 250, ry + 16, "[A] Restaurar", kGreen, kDarkText);
            drawBadge(x + w - 125, ry + 16, "[X] Apagar", kRed, kText);

            std::string id = q.id, orig = q.original;
            addHit(x, ry, w, rowH, [this, idx, id, orig]() {
                toolsCursor_ = idx;
                openConfirm("Restaurar item", "Mover de volta para " + displayPath(orig) + "?", true, false, [this, id]() {
                    auto r = restoreQuarantine(id);
                    showToast(r.message, !r.ok, 4500);
                    reloadAll(false);
                });
            });
        }
    } else {
        // Cleanup & Signatures tools
        struct CleanupItem { std::string title; std::string desc; bool danger; std::function<void()> run; };
        std::vector<CleanupItem> items = {
            {"Arquivar todos os relatórios Resolvidos",
             "Move reports marcados como Resolvido para /switch/FNS-Doctor/archive/.", false,
             [this]() {
                 int n = store_.archiveResolved();
                 showToast(strfmt("%d relatório(s) arquivado(s).", n));
                 reloadAll(false);
             }},
            {"Apagar relatórios com mais de 30 dias",
             "Remove logs antigos sem tocar em pastas críticas do sistema.", true,
             [this]() {
                 int n = store_.deleteOlderThan(30);
                 showToast(strfmt("%d relatório(s) antigo(s) apagado(s).", n));
                 reloadAll(true);
             }},
            {"Esvaziar arquivo morto (archive)",
             "Apaga permanentemente os relatórios arquivados em /switch/FNS-Doctor/archive/.", true,
             [this]() {
                 int n = store_.purgeArchive();
                 showToast(strfmt("%d arquivo(s) removido(s) do arquivo morto.", n));
                 reloadAll(true);
             }},
            {"Recarregar signatures.json do cartão SD",
             "Releitura imediata de /switch/FNS-Doctor/signatures.json sem reiniciar o app.", false,
             [this]() {
                 bool ok = loadSignatures(paths::Signatures);
                 showToast(ok ? strfmt("Base recarregada (%zu regras).", signatures().rules.size()) : signatures().error, !ok);
                 reloadAll(false);
             }},
            {"Restaurar signatures.json padrão",
             "Sobrescreve /switch/FNS-Doctor/signatures.json com a base embutida no .nro.", true,
             [this]() {
                 bool ok = installDefaultSignatures("romfs:/signatures.json", true) && loadSignatures(paths::Signatures);
                 showToast(ok ? "signatures.json padrão restaurado." : "Falha ao restaurar signatures.json.", !ok);
                 reloadAll(false);
             }},
        };

        if (toolsCursor_ >= (int)items.size()) toolsCursor_ = (int)items.size() - 1;
        for (int i = 0; i < (int)items.size(); ++i) {
            bool sel = (i == toolsCursor_);
            int ry = y + i * (rowH + 8);
            drawRect(x, ry, w, rowH, sel ? kBgCardHi : kBgCard);
            if (sel) drawOutline(x, ry, w, rowH, items[i].danger ? kRed : kAccent, 2);
            drawText(fontBody_, items[i].title, x + 16, ry + 8, items[i].danger ? kAmber : kText);
            drawText(fontSmall_, items[i].desc, x + 16, ry + 32, kTextSec, w - 32);

            auto fn = items[i].run;
            std::string ttl = items[i].title, dsc = items[i].desc;
            bool dng = items[i].danger;
            addHit(x, ry, w, rowH, [this, i, ttl, dsc, dng, fn]() {
                toolsCursor_ = i;
                if (dng) openConfirm(ttl, dsc, false, true, fn);
                else fn();
            });
        }
    }
}

// ---------------------------------------------------------------------------
// Input handling
// ---------------------------------------------------------------------------
void App::handleInput(u64 kDown, u64 kHeld, bool tapped, int tx, int ty) {
    if (kDown & HidNpadButton_Plus) {
        exitRequested_ = true;
        return;
    }

    if (tapped) {
        // Iterate backwards so modal hits override underlying hits
        for (int i = (int)hits_.size() - 1; i >= 0; --i) {
            const auto& r = hits_[i].rect;
            if (tx >= r.x && tx <= r.x + r.w && ty >= r.y && ty <= r.y + r.h) {
                auto cb = hits_[i].onTap;
                if (cb) cb();
                return;
            }
        }
    }

    if (modal_.open) {
        if (kDown & HidNpadButton_B) {
            modal_.open = false;
        } else if (kDown & HidNpadButton_A) {
            auto cb = modal_.onConfirm;
            modal_.open = false;
            if (cb) cb();
        }
        return;
    }

    // Tab switching with L / R
    if (kDown & HidNpadButton_R) {
        activeTab_ = (Tab)(((int)activeTab_ + 1) % (int)Tab::Count);
        if (activeTab_ == Tab::Technical) ensureRawLoaded();
        return;
    }
    if (kDown & HidNpadButton_L) {
        activeTab_ = (Tab)(((int)activeTab_ + (int)Tab::Count - 1) % (int)Tab::Count);
        if (activeTab_ == Tab::Technical) ensureRawLoaded();
        return;
    }

    switch (activeTab_) {
        case Tab::Diagnosis: handleDiagnosisInput(kDown); break;
        case Tab::Timeline:  handleTimelineInput(kDown); break;
        case Tab::Technical: handleTechnicalInput(kDown, kHeld); break;
        case Tab::Compare:   handleCompareInput(kDown); break;
        case Tab::Tools:     handleToolsInput(kDown); break;
        default: break;
    }
}

void App::handleDiagnosisInput(u64 kDown) {
    if (kDown & HidNpadButton_Minus) {
        reloadAll(true);
        showToast("Relatórios recarregados.");
        return;
    }
    if (!hasDiag_) return;

    if (kDown & (HidNpadButton_Down | HidNpadButton_StickLDown)) {
        if (!currentDiag_.actions.empty()) diagActionIdx_ = (diagActionIdx_ + 1) % (int)currentDiag_.actions.size();
    } else if (kDown & (HidNpadButton_Up | HidNpadButton_StickLUp)) {
        if (!currentDiag_.actions.empty()) diagActionIdx_ = (diagActionIdx_ + (int)currentDiag_.actions.size() - 1) % (int)currentDiag_.actions.size();
    } else if (kDown & HidNpadButton_A) {
        if (diagActionIdx_ >= 0 && diagActionIdx_ < (int)currentDiag_.actions.size()) {
            const auto& a = currentDiag_.actions[diagActionIdx_];
            if (a.executable()) {
                openConfirm(a.label, a.detail.empty() ? "Deseja executar esta correção agora?" : a.detail,
                            a.needsReboot, false, [this, a]() {
                                ActionResult res = executeAction(a);
                                showToast(res.message, !res.ok, 5000);
                                reloadAll(false);
                            });
            } else {
                showToast(a.detail.empty() ? a.label : a.detail, false, 4500);
            }
        }
    } else if (kDown & HidNpadButton_Y) {
        cycleSelectedStatus();
    } else if (kDown & HidNpadButton_X) {
        exportSelected();
    } else if (kDown & HidNpadButton_ZR) {
        activeTab_ = Tab::Technical;
        ensureRawLoaded();
    }
}

void App::handleTimelineInput(u64 kDown) {
    auto list = filteredGroups();
    if (kDown & HidNpadButton_X) {
        filterMode_ = (filterMode_ + 1) % 5;
        timelineCursor_ = 0; timelineScroll_ = 0;
        return;
    }
    if (kDown & HidNpadButton_Y) {
        collapseRepeats_ = !collapseRepeats_;
        store_.buildGroups(collapseRepeats_);
        timelineCursor_ = 0; timelineScroll_ = 0;
        selectGroup(0);
        return;
    }
    if (list.empty()) return;

    if (kDown & (HidNpadButton_Down | HidNpadButton_StickLDown)) {
        timelineCursor_ = std::min((int)list.size() - 1, timelineCursor_ + 1);
    } else if (kDown & (HidNpadButton_Up | HidNpadButton_StickLUp)) {
        timelineCursor_ = std::max(0, timelineCursor_ - 1);
    } else if (kDown & HidNpadButton_A) {
        selectGroup(list[timelineCursor_]);
        activeTab_ = Tab::Diagnosis;
    } else if (kDown & HidNpadButton_ZL) {
        int entryIdx = store_.groups[list[timelineCursor_]].primary;
        if (compareA_ == entryIdx) {
            compareA_ = -1;
            showToast("Desmarcado da Comparação A.");
        } else if (compareB_ == entryIdx) {
            compareB_ = -1;
            showToast("Desmarcado da Comparação B.");
        } else if (compareA_ < 0) {
            compareA_ = entryIdx;
            showToast("Marcado como Crash A para comparação.");
        } else {
            compareB_ = entryIdx;
            showToast("Marcado como Crash B para comparação.");
        }
    } else if (kDown & HidNpadButton_Minus) {
        int gIdx = list[timelineCursor_];
        int entryIdx = store_.groups[gIdx].primary;
        bool isArch = store_.entries[entryIdx].archived;
        if (!isArch) {
            openConfirm("Arquivar relatório", "Mover este relatório para /switch/FNS-Doctor/archive/?", false, false, [this, entryIdx]() {
                store_.archiveEntry(entryIdx);
                showToast("Relatório arquivado.");
                reloadAll(false);
            });
        } else {
            openConfirm("Apagar permanentemente", "Remover este relatório arquivado do cartão SD?", false, true, [this, entryIdx]() {
                store_.deleteEntry(entryIdx);
                showToast("Relatório apagado.");
                reloadAll(false);
            });
        }
    }
}

void App::handleTechnicalInput(u64 kDown, u64 kHeld) {
    if (kDown & HidNpadButton_Y) {
        techSub_ = (techSub_ == TechSubTab::Summary) ? TechSubTab::RawLog : TechSubTab::Summary;
        techScroll_ = 0;
        if (techSub_ == TechSubTab::RawLog) ensureRawLoaded();
    } else if (kDown & HidNpadButton_X) {
        exportSelected();
    } else if (kHeld & (HidNpadButton_Down | HidNpadButton_StickLDown)) {
        techScroll_ += 1;
    } else if (kHeld & (HidNpadButton_Up | HidNpadButton_StickLUp)) {
        techScroll_ = std::max(0, techScroll_ - 1);
    } else if (kDown & HidNpadButton_ZR) {
        techScroll_ += 15;
    } else if (kDown & HidNpadButton_ZL) {
        techScroll_ = std::max(0, techScroll_ - 15);
    }
}

void App::handleCompareInput(u64 kDown) {
    if (kDown & HidNpadButton_Y) {
        std::swap(compareA_, compareB_);
    } else if (kDown & (HidNpadButton_Down | HidNpadButton_StickLDown)) {
        compareScroll_++;
    } else if (kDown & (HidNpadButton_Up | HidNpadButton_StickLUp)) {
        compareScroll_ = std::max(0, compareScroll_ - 1);
    }
}

void App::handleToolsInput(u64 kDown) {
    if (kDown & HidNpadButton_ZR) {
        toolsSec_ = (ToolsSection)(((int)toolsSec_ + 1) % (int)ToolsSection::Count);
        toolsCursor_ = 0; toolsScroll_ = 0;
        return;
    }
    if (kDown & HidNpadButton_ZL) {
        toolsSec_ = (ToolsSection)(((int)toolsSec_ + (int)ToolsSection::Count - 1) % (int)ToolsSection::Count);
        toolsCursor_ = 0; toolsScroll_ = 0;
        return;
    }
    if (kDown & HidNpadButton_Minus) {
        reloadAll(false);
        showToast("Ambiente e quarentena atualizados.");
        return;
    }

    int count = 0;
    std::vector<const ContentEntry*> syms;
    for (const auto& c : env_.contents) if (c.isSysmodule()) syms.push_back(&c);
    if (toolsSec_ == ToolsSection::Sysmodules) count = (int)syms.size();
    else if (toolsSec_ == ToolsSection::Overlays) count = (int)env_.overlays.size();
    else if (toolsSec_ == ToolsSection::Quarantine) count = (int)quarantine_.size();
    else count = 5;

    if (count == 0) return;

    if (kDown & (HidNpadButton_Down | HidNpadButton_StickLDown)) {
        toolsCursor_ = std::min(count - 1, toolsCursor_ + 1);
    } else if (kDown & (HidNpadButton_Up | HidNpadButton_StickLUp)) {
        toolsCursor_ = std::max(0, toolsCursor_ - 1);
    } else if (kDown & HidNpadButton_A) {
        if (toolsSec_ == ToolsSection::Sysmodules) {
            const auto* c = syms[toolsCursor_];
            uint64_t tid = c->tid;
            bool enable = !c->boot2;
            openConfirm(enable ? ("Ativar " + c->name) : ("Desativar " + c->name),
                        enable ? "Reativar boot2.flag deste sysmodule?" : "Desativar boot2.flag deste sysmodule?",
                        true, !enable, [this, tid, enable]() {
                            auto r = setSysmoduleBoot(tid, enable);
                            showToast(r.message, !r.ok, 4500);
                            reloadAll(false);
                        });
        } else if (toolsSec_ == ToolsSection::Overlays) {
            const auto& o = env_.overlays[toolsCursor_];
            std::string p = o.path, nm = o.name;
            openConfirm("Quarentenar " + nm, "Mover " + displayPath(p) + " para a quarentena?", true, false, [this, p, nm]() {
                auto r = quarantinePath(p, "Overlay " + nm);
                showToast(r.message, !r.ok, 4500);
                reloadAll(false);
            });
        } else if (toolsSec_ == ToolsSection::Quarantine) {
            const auto& q = quarantine_[toolsCursor_];
            std::string id = q.id, orig = q.original;
            openConfirm("Restaurar item", "Restaurar para " + displayPath(orig) + "?", true, false, [this, id]() {
                auto r = restoreQuarantine(id);
                showToast(r.message, !r.ok, 4500);
                reloadAll(false);
            });
        } else {
            // Cleanup actions
            if (toolsCursor_ == 0) {
                int n = store_.archiveResolved();
                showToast(strfmt("%d relatório(s) arquivado(s).", n));
                reloadAll(false);
            } else if (toolsCursor_ == 1) {
                openConfirm("Apagar relatórios > 30 dias", "Deseja apagar permanentemente logs com mais de 30 dias?", false, true, [this]() {
                    int n = store_.deleteOlderThan(30);
                    showToast(strfmt("%d relatório(s) apagado(s).", n));
                    reloadAll(true);
                });
            } else if (toolsCursor_ == 2) {
                openConfirm("Esvaziar arquivo morto", "Apagar todos os relatórios arquivados?", false, true, [this]() {
                    int n = store_.purgeArchive();
                    showToast(strfmt("%d arquivo(s) removido(s).", n));
                    reloadAll(true);
                });
            } else if (toolsCursor_ == 3) {
                bool ok = loadSignatures(paths::Signatures);
                showToast(ok ? strfmt("Base recarregada (%zu regras).", signatures().rules.size()) : signatures().error, !ok);
                reloadAll(false);
            } else if (toolsCursor_ == 4) {
                openConfirm("Restaurar signatures.json padrão", "Sobrescrever /switch/FNS-Doctor/signatures.json?", false, true, [this]() {
                    bool ok = installDefaultSignatures("romfs:/signatures.json", true) && loadSignatures(paths::Signatures);
                    showToast(ok ? "signatures.json padrão restaurado." : "Falha ao restaurar.", !ok);
                    reloadAll(false);
                });
            }
        }
    } else if ((kDown & HidNpadButton_X) && toolsSec_ == ToolsSection::Quarantine) {
        const auto& q = quarantine_[toolsCursor_];
        std::string id = q.id;
        openConfirm("Apagar da quarentena", "Remover permanentemente " + displayPath(q.original) + " da quarentena?", false, true, [this, id]() {
            auto r = deleteQuarantine(id);
            showToast(r.message, !r.ok);
            reloadAll(false);
        });
    }
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------
void App::run() {
    while (appletMainLoop() && !exitRequested_) {
        ++frameCount_;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                exitRequested_ = true;
                return;
            }
        }

        padUpdate(&pad_);
        u64 kDown = padGetButtonsDown(&pad_);
        u64 kHeld = padGetButtons(&pad_);

        bool tapped = false;
        int tx = 0, ty = 0;
        HidTouchScreenState touch{};
        if (hidGetTouchScreenStates(&touch, 1) && touch.count > 0) {
            if (!prevTouchActive_) {
                tapped = true;
                tx = (int)touch.touches[0].x;
                ty = (int)touch.touches[0].y;
            }
            prevTouchActive_ = true;
        } else {
            prevTouchActive_ = false;
        }

        if (initialLoadPending_ && frameCount_ >= 2) {
            initialLoadPending_ = false;
            queryVersions(env_);
            reloadAll(true);
        }

        if (!initialLoadPending_) {
            handleInput(kDown, kHeld, tapped, tx, ty);
        } else if (kDown & HidNpadButton_Plus) {
            exitRequested_ = true;
        }

        // Render frame
        hits_.clear();
        SDL_SetRenderDrawColor(renderer_, kBgMain.r, kBgMain.g, kBgMain.b, 255);
        SDL_RenderClear(renderer_);
        renderHeader();
        renderSidebar();

        if (initialLoadPending_) {
            drawRect(kContentX, kContentY + 80, kContentW, 180, kBgCard);
            drawOutline(kContentX, kContentY + 80, kContentW, 180, kAccent, 2);
            drawText(fontTitle_, "FNS Doctor — Analisando cartão SD...", kContentX + 32, kContentY + 124, kAccent);
            drawText(fontBody_, "Lendo relatórios em /atmosphere/crash_reports, fatal_errors e erpt_reports...",
                     kContentX + 32, kContentY + 172, kTextSec);
        } else {
            switch (activeTab_) {
                case Tab::Diagnosis: renderDiagnosisTab(); break;
                case Tab::Timeline:  renderTimelineTab(); break;
                case Tab::Technical: renderTechnicalTab(); break;
                case Tab::Compare:   renderCompareTab(); break;
                case Tab::Tools:     renderToolsTab(); break;
                default: break;
            }
        }

        renderFooter();
        renderModal();
        renderToast();
        SDL_RenderPresent(renderer_);
    }
}

} // namespace fnsd::ui
