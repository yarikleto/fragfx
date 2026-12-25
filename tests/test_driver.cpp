// Test-only library, never part of a release. Loaded next to libafx.dylib by tests/game.sh.
// Runs console commands written to $AFX_TEST_COMMANDS (one per line) on the game's main thread.
// The game's own -netconport is not usable on macOS: its blocking recv() freezes the main loop.
#include "../src/core/sdk.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <string>
#include <unistd.h>

namespace {
constexpr int kClientCmdUnrestricted = 113; // VEngineClient014, the call -netconport itself uses

void Tick(void *) {
    static void *engine = nullptr;
    if (!engine) {
        void *lib = dlopen("engine.dylib", RTLD_NOW | RTLD_NOLOAD);
        auto create = lib ? reinterpret_cast<sdk::CreateInterfaceFn>(dlsym(lib, "CreateInterface")) : nullptr;
        engine = create ? create("VEngineClient014", nullptr) : nullptr;
        if (!engine) return;
    }
    static const std::string path = getenv("AFX_TEST_COMMANDS");
    std::string taken = path + ".taken";
    if (rename(path.c_str(), taken.c_str())) return; // nothing new
    if (FILE *f = fopen(taken.c_str(), "r")) {
        char line[512];
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (*line) sdk::VCall<void, const char *, bool>(engine, kClientCmdUnrestricted, line, true);
        }
        fclose(f);
    }
    unlink(taken.c_str());
}

__attribute__((constructor)) void Start() {
    if (strcmp(getprogname(), "csgo_osx64") || !getenv("AFX_TEST_COMMANDS")) return;
    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), NSEC_PER_SEC / 10, 0);
    dispatch_source_set_event_handler_f(timer, Tick);
    dispatch_resume(timer);
}
} // namespace
