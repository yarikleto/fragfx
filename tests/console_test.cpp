// Registers and runs our command against the game's real libvstdlib.dylib, without starting the game.
#include "../src/core/camera.h"
#include "../src/core/console.h"
#include "../src/core/hud.h"
#include "../src/core/killfeed.h"
#include "../src/core/layering.h"
#include "../src/core/mute.h"
#include "../src/core/stats.h"
#include "../src/core/engine.h"
#include "../src/core/recorder.h"
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <initializer_list>

// Stubs: this test only covers command registration.
std::string recorder::Command(const sdk::CCommand &) { return ""; }
std::string camera::Command(const sdk::CCommand &) { return ""; }
std::string camera::PathCommand(const sdk::CCommand &) { return ""; }
std::string hud::Command(const sdk::CCommand &) { return ""; }
std::string killfeed::Command(const sdk::CCommand &) { return ""; }
std::string layering::Command(const sdk::CCommand &) { return ""; }
std::string mute::Command(const sdk::CCommand &) { return ""; }

int main() {
    if (!dlopen("libtier0.dylib", RTLD_NOW | RTLD_GLOBAL) || !dlopen("libvstdlib.dylib", RTLD_NOW | RTLD_GLOBAL)) {
        fprintf(stderr, "%s\n", dlerror());
        return 1;
    }
    stats::frames = 7;
    if (!console::Init()) return 1;
    auto f = reinterpret_cast<sdk::CreateInterfaceFn (*)()>(dlsym(RTLD_DEFAULT, "VStdLib_GetICVarFactory"))();
    for (const char *name : {"afx_record", "afx_cam", "afx_path", "afx_hud", "afx_killfeed", "afx_mute", "afx_layer"})
        if (!sdk::VCall<void *>(f("VEngineCvar007", nullptr), sdk::kFindCommand, name)) return 1;
    void *cmd = sdk::VCall<void *>(f("VEngineCvar007", nullptr), sdk::kFindCommand, "afx_version");
    if (strcmp(sdk::VCall<const char *>(cmd, 7), "afx_version") || !sdk::VCall<bool>(cmd, 9)) return 1;
    sdk::CCommand args{};
    sdk::VCall<void, const sdk::CCommand &>(cmd, 15, args);
    puts("PASS");
}
