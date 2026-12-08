// FNS Doctor - Horizon OS-inspired SDL2 standalone UI
#pragma once

#include "fnsd/core.hpp"

#include <SDL.h>
#include <SDL_ttf.h>
#include <switch.h>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace fnsd::ui {

enum class Tab {
    Diagnosis = 0,
    Timeline  = 1,
    Technical = 2,
    Compare   = 3,
    Tools     = 4,
    Count     = 5
};

enum class TechSubTab {
    Summary = 0,
    RawLog  = 1
};

enum class ToolsSection {
    Sysmodules = 0,
    Overlays   = 1,
    Quarantine = 2,
    Cleanup    = 3,
    Count      = 4
};

struct Modal {
    bool open = false;
    std::string title;
    std::string body;
    std::string confirmLabel = "Confirmar";
    bool needsReboot = false;
    bool danger = false;
    std::function<void()> onConfirm;
};

struct TouchHit {
    SDL_Rect rect{};
    std::function<void()> onTap;
};

class App {
public:
    App() = default;
    ~App();

    bool init();
    void run();
    void shutdown();

private:
    struct CachedTex {
        SDL_Texture* tex = nullptr;
        int w = 0;
        int h = 0;
    };

    // Data refresh
    void reloadAll(bool selectNewest = false);
    void selectGroup(int groupIdx);
    void ensureRawLoaded();

    // Rendering primitives
    void drawRect(int x, int y, int w, int h, SDL_Color c);
    void drawOutline(int x, int y, int w, int h, SDL_Color c, int t = 2);
    void drawText(TTF_Font* font, const std::string& text, int x, int y, SDL_Color c, int maxW = 0);
    int measureText(TTF_Font* font, const std::string& text);
    int drawWrapped(TTF_Font* font, const std::string& text, int x, int y, int maxW, int lineH, SDL_Color c, int maxLines = 0);
    std::vector<std::string> wrapLines(TTF_Font* font, const std::string& text, int maxW);
    void drawBadge(int x, int y, const std::string& text, SDL_Color bg, SDL_Color fg, int* outW = nullptr);
    void clearTextCache();
    void addHit(int x, int y, int w, int h, std::function<void()> cb);

    // Chrome
    void renderHeader();
    void renderSidebar();
    void renderFooter();
    void renderModal();
    void renderToast();

    // Tabs
    void renderDiagnosisTab();
    void renderTimelineTab();
    void renderTechnicalTab();
    void renderCompareTab();
    void renderToolsTab();

    // Input
    void handleInput(u64 kDown, u64 kHeld, bool tapped, int tx, int ty);
    void handleDiagnosisInput(u64 kDown);
    void handleTimelineInput(u64 kDown);
    void handleTechnicalInput(u64 kDown, u64 kHeld);
    void handleCompareInput(u64 kDown);
    void handleToolsInput(u64 kDown);

    // Helpers
    void openConfirm(const std::string& title, const std::string& body, bool needsReboot, bool danger, std::function<void()> cb);
    void showToast(const std::string& msg, bool isError = false, int ms = 3500);
    void cycleSelectedStatus();
    void exportSelected();
    const CrashReport* currentReport() const;
    const ReportGroup* currentGroup() const;
    std::vector<int> filteredGroups() const;

    // SDL / Fonts
    bool initialized_ = false;
    bool exitRequested_ = false;
    bool initialLoadPending_ = true;
    int frameCount_ = 0;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    TTF_Font* fontTitle_ = nullptr;
    TTF_Font* fontHeader_ = nullptr;
    TTF_Font* fontBody_ = nullptr;
    TTF_Font* fontSmall_ = nullptr;
    TTF_Font* fontMono_ = nullptr;
    std::unordered_map<std::string, CachedTex> textCache_;

    // Input
    PadState pad_{};
    bool prevTouchActive_ = false;
    std::vector<TouchHit> hits_;

    // Domain state
    Environment env_;
    ReportStore store_;
    std::vector<QuarantineItem> quarantine_;

    Tab activeTab_ = Tab::Diagnosis;
    int selectedGroup_ = 0;
    Diagnosis currentDiag_;
    bool hasDiag_ = false;

    // Diagnosis tab
    int diagActionIdx_ = 0;
    int diagScroll_ = 0;

    // Timeline tab
    int timelineCursor_ = 0;
    int timelineScroll_ = 0;
    bool collapseRepeats_ = true;
    int filterMode_ = 0; // 0=Todos ativos, 1=Novos, 2=Resolvidos, 3=Arquivados, 4=Todos

    // Technical tab
    TechSubTab techSub_ = TechSubTab::Summary;
    int techScroll_ = 0;
    std::string rawKey_;
    std::vector<std::string> rawLines_;

    // Compare tab
    int compareA_ = -1; // index into store_.entries
    int compareB_ = -1;
    int compareScroll_ = 0;

    // Tools tab
    ToolsSection toolsSec_ = ToolsSection::Sysmodules;
    int toolsCursor_ = 0;
    int toolsScroll_ = 0;

    // Modal & Toast
    Modal modal_;
    std::string toastMsg_;
    bool toastError_ = false;
    uint64_t toastUntilMs_ = 0;
};

} // namespace fnsd::ui
