// FNS Doctor - Switch standalone homebrew entrypoint
#include "fnsd/core.hpp"
#include "ui.hpp"

#include <cstdio>
#include <switch.h>

namespace {
void bootLog(const char* msg) {
    fnsd::mkdirs(fnsd::paths::AppRoot);
    FILE* f = fopen("sdmc:/switch/FNS-Doctor/debug.log", "a");
    if (f) {
        fprintf(f, "%s\n", msg);
        fclose(f);
    }
}
} // namespace

int main(int, char**) {
    // Truncate previous debug.log on startup
    fnsd::mkdirs(fnsd::paths::AppRoot);
    if (FILE* f = fopen("sdmc:/switch/FNS-Doctor/debug.log", "w")) {
        fprintf(f, "=== FNS Doctor v%s startup ===\n", fnsd::kVersion);
        fclose(f);
    }

    Result rcRomfs = romfsInit();
    bootLog(R_SUCCEEDED(rcRomfs) ? "[OK] romfsInit" : "[WARN] romfsInit falhou");

    Result rcSet = setsysInitialize();
    bootLog(R_SUCCEEDED(rcSet) ? "[OK] setsysInitialize" : "[WARN] setsysInitialize falhou");

    Result rcPl = plInitialize(PlServiceType_User);
    if (R_FAILED(rcPl)) {
        rcPl = plInitialize(PlServiceType_System);
    }
    bootLog(R_SUCCEEDED(rcPl) ? "[OK] plInitialize" : "[ERR] plInitialize falhou");

    fnsd::knowledgeInitNs();
    bootLog("[OK] knowledgeInitNs");

    // Install bundled signatures.json to SD on first run (without overwriting user edits)
    if (R_SUCCEEDED(rcRomfs)) {
        fnsd::installDefaultSignatures("romfs:/signatures.json", false);
    }
    if (!fnsd::loadSignatures(fnsd::paths::Signatures) && R_SUCCEEDED(rcRomfs)) {
        fnsd::loadSignatures("romfs:/signatures.json");
    }
    bootLog("[OK] signatures");

    {
        fnsd::ui::App app;
        if (app.init()) {
            bootLog("[OK] App::init -> entering main loop");
            app.run();
            bootLog("[OK] App::run exited cleanly");
        } else {
            bootLog("[ERR] App::init falhou");
        }
        app.shutdown();
    }

    fnsd::knowledgeExitNs();
    if (R_SUCCEEDED(rcPl)) plExit();
    if (R_SUCCEEDED(rcSet)) setsysExit();
    if (R_SUCCEEDED(rcRomfs)) romfsExit();
    return 0;
}
