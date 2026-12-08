// FNS Doctor - Switch standalone homebrew entrypoint
#include "fnsd/core.hpp"
#include "ui.hpp"

#include <switch.h>

int main(int, char**) {
    romfsInit();
    setsysInitialize();
    timeInitialize();
    plInitialize(PlServiceType_User);
    fnsd::knowledgeInitNs();

    // Install bundled signatures.json to SD on first run (without overwriting user edits)
    fnsd::installDefaultSignatures("romfs:/signatures.json", false);
    if (!fnsd::loadSignatures(fnsd::paths::Signatures)) {
        fnsd::loadSignatures("romfs:/signatures.json");
    }

    {
        fnsd::ui::App app;
        if (app.init()) {
            app.run();
        }
        app.shutdown();
    }

    fnsd::knowledgeExitNs();
    plExit();
    timeExit();
    setsysExit();
    romfsExit();
    return 0;
}
