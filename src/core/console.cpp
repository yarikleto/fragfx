#include "console.h"
#include "camera.h"
#include "hud.h"
#include "recorder.h"
#include "stats.h"
#include <cstdarg>
#include <cstdio>
#include <dlfcn.h>

int sdk::ConCommandBase::dllId = 0;

namespace {
using MsgFn = void (*)(const char *, ...);
MsgFn g_msg = nullptr;

void CmdVersion(const sdk::CCommand &) {
    console::Print("afx-mac %s | frames presented: %llu | main-thread ticks: %llu\n", AFX_VERSION,
                   (unsigned long long)stats::frames.load(), (unsigned long long)stats::ticks.load());
}
} // namespace

namespace console {

void Print(const char *fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (g_msg) g_msg("%s", buf);
    fprintf(stderr, "[afx-mac] %s", buf);
}

bool Init() {
    g_msg = reinterpret_cast<MsgFn>(dlsym(RTLD_DEFAULT, "Msg"));
    auto getFactory = reinterpret_cast<sdk::CreateInterfaceFn (*)()>(dlsym(RTLD_DEFAULT, "VStdLib_GetICVarFactory"));
    if (!getFactory) {
        fprintf(stderr, "[afx-mac] VStdLib_GetICVarFactory not found\n");
        return false;
    }
    void *cvar = getFactory()("VEngineCvar007", nullptr);
    if (!cvar) {
        fprintf(stderr, "[afx-mac] VEngineCvar007 not available\n");
        return false;
    }
    sdk::ConCommandBase::dllId = sdk::VCall<int>(cvar, sdk::kAllocateDLLIdentifier);

    // Intentionally leaked: the engine keeps pointers to it until process exit.
    static auto *version = new sdk::ConCommand("afx_version", "Shows the afx-mac version and hook status.", CmdVersion);
    sdk::VCall<void>(cvar, sdk::kRegisterConCommand, static_cast<sdk::ConCommandBase *>(version), 0);

    static const struct { const char *name, *help; sdk::CommandCallback run; } commands[] = {
        {"afx_record", "Records video: afx_record start <file> [fps] [h264|prores], afx_record stop.", recorder::Command},
        {"afx_cam", "Free camera: afx_cam on|off, afx_cam speed|fov|roll <number>.", camera::Command},
        {"afx_path", "Camera path: afx_path add|list|clear|play|stop, afx_path remove <number>, afx_path save|load <file>.",
         camera::PathCommand},
        {"afx_hud", "Chooses the visible HUD: afx_hud full|killfeed|none.", hud::Command},
    };
    for (auto &c : commands)
        sdk::VCall<void>(cvar, sdk::kRegisterConCommand,
                         static_cast<sdk::ConCommandBase *>(new sdk::ConCommand(c.name, c.help, c.run)), 0);

    if (sdk::VCall<void *>(cvar, sdk::kFindCommand, "afx_version") != version) {
        fprintf(stderr, "[afx-mac] command registration failed\n");
        return false;
    }
    return true;
}

} // namespace console
