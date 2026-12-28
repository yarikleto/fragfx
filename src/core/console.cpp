#include "console.h"
#include "camera.h"
#include "hud.h"
#include "killfeed.h"
#include "layering.h"
#include "mute.h"
#include "recorder.h"
#include "stats.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>

int sdk::ConCommandBase::dllId = 0;

namespace {
using MsgFn = void (*)(const char *, ...);
MsgFn g_msg = nullptr;

std::string CmdVersion(const sdk::CCommand &) {
    console::Print("FragFX %s | frames presented: %llu | main-thread ticks: %llu\n", AFX_VERSION,
                   (unsigned long long)stats::frames.load(), (unsigned long long)stats::ticks.load());
    return "";
}

using Function = std::string (*)(const sdk::CCommand &);

const struct { const char *name, *help; Function run; } kCommands[] = {
    {"afx_version", "Shows the FragFX version and hook status.", CmdVersion},
    {"afx_record", "Records video: afx_record start <file> [fps] [formats] [slow] [crf], afx_record stop, afx_record blur <samples> [shutter=<degrees>] [trail=<percent>], afx_record blur off, afx_record blur, afx_record sound video|file|both|off, afx_record sound, afx_record format list, afx_record format add <name> <ending> \"<options>\", afx_record format edit <name> \"<options>\", afx_record format edit <name> + \"<options>\", afx_record format remove <name>, afx_record set <variable> <value>|default, afx_record set default, afx_record set.", recorder::Command},
    {"afx_cam", "Free camera: afx_cam on|off, afx_cam speed|fov|roll <number>, afx_cam position <x>|* <y>|* <z>|*, afx_cam angles <pitch>|* <yaw>|* <roll>|*, afx_cam set <name> <value>|default, afx_cam set default, afx_cam set, afx_cam views add|remove <name>, afx_cam views show <name> [position] [angles] [fov], afx_cam views list|clear, afx_cam views save|load <file>.", camera::Command},
    {"afx_path", "Camera path: afx_path add|list|clear|play|stop, afx_path remove <number>, afx_path save|load <file>, afx_path draw on|off, afx_path draw axes|cameras on|off, afx_path draw numbers <size>|off, afx_path smooth position|angles|fov line|curve, afx_path hold on|off, afx_path select all|none|invert, afx_path select [add] points <number> [number], afx_path select [add] from <time> to <time>, afx_path select [add] from <time> count <number>, afx_path move <time>|+<seconds>|-<seconds>, afx_path length <seconds>, afx_path place|angles|fov here, afx_path place <x>|* <y>|* <z>|*, afx_path angles <pitch>|* <yaw>|* <roll>|*, afx_path fov <degrees>, afx_path turn <pitch> <yaw> <roll>, afx_path anchor <number>|<view> here|<view>, afx_path offset now[#<number>][+|-<seconds>], afx_path offset +<seconds>|-<seconds>, afx_path offset none. A time is a tick, or now, now+2.5 or now-1 with seconds.",
     camera::PathCommand},
    {"afx_hud", "Chooses the visible HUD: afx_hud full|crosshair|killfeed|none.", hud::Command},
    {"afx_killfeed",
     "Chooses, changes and makes up kills in the kill feed: afx_killfeed player <player>, afx_killfeed all, afx_killfeed keep on|off, afx_killfeed mark <player>|none, afx_killfeed seconds|own-seconds <number>|default, afx_killfeed rule add <option>=<value> ..., afx_killfeed rule edit <number> <option>=<value> ..., afx_killfeed rule move <number> <number>, afx_killfeed rule remove <number>, afx_killfeed rule list|clear, afx_killfeed fake <option>=<value> ..., afx_killfeed players, afx_killfeed numbers on|only|off, afx_killfeed debug on|off.",
     killfeed::Command},
    {"afx_layer",
     "Records parts of the picture as files of their own: afx_layer add <kind> [name], afx_layer remove <name>|all, afx_layer list, afx_layer move <name> <place>, afx_layer show <name>|all|none, afx_layer set <name> <setting> <value>, afx_layer rule add <name> <option>=<value> ..., afx_layer rule edit <name> <number> <option>=<value> ..., afx_layer rule move <name> <number> <number>, afx_layer rule remove <name> <number>, afx_layer rule list|clear <name>, afx_layer pick [<x> <y>], afx_layer effect <layer> list, afx_layer effect <layer> <effect> on|off, afx_layer effect <layer> <effect> <setting> <value>|default, afx_layer effect <layer> save <file>, afx_layer effect folder add|remove <folder>. The kinds are clean, world, players, hud, mask, depth, world-depth and players-depth.",
     layering::Command},
    {"afx_mute",
     "Mutes sounds: afx_mute <kind> [kind] [kind] [kind], afx_mute none, afx_mute add <name>, afx_mute remove <name>|<number>, afx_mute list, afx_mute show on|off. The kinds are radio, announcer, music and voice.",
     mute::Command},
};

class Command : public sdk::ConCommand {
public:
    Command(const char *name, const char *help, Function run) : ConCommand(name, help, nullptr), run_(run) {}
    void Dispatch(const sdk::CCommand &args) override {
        const std::string problem = run_(args);
        if (!problem.compare(0, 6, "Usage:")) console::Print("%s\n", problem.c_str());
        else if (!problem.empty()) console::Print("%s: %s\n", GetName(), problem.c_str());
    }

private:
    Function run_;
};

bool Split(const std::string &line, sdk::CCommand &args) {
    args = {};
    if (line.size() >= sizeof args.argSBuffer) return false;
    strcpy(args.argSBuffer, line.c_str());
    args.argv0Size = int(std::min(line.find_first_of(" \t"), line.size()));
    size_t used = 0;
    for (size_t at = 0; (at = line.find_first_not_of(" \t", at)) != std::string::npos;) {
        const bool quoted = line[at] == '"';
        size_t end = std::min(quoted ? line.find('"', at + 1) : line.find_first_of(" \t\"", at), line.size());
        std::string word = line.substr(at + quoted, end - at - quoted);
        if (used + word.size() + 1 > sizeof args.argvBuffer || args.argc == 64) return false;
        args.argv[args.argc++] = strcpy(args.argvBuffer + used, word.c_str());
        used += word.size() + 1;
        at = end + quoted;
    }
    return true;
}
}

namespace console {

void Print(const char *fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (g_msg) g_msg("%s", buf);
    fprintf(stderr, "[FragFX] %s", buf);
}

bool Init() {
    g_msg = reinterpret_cast<MsgFn>(dlsym(RTLD_DEFAULT, "Msg"));
    auto getFactory = reinterpret_cast<sdk::CreateInterfaceFn (*)()>(dlsym(RTLD_DEFAULT, "VStdLib_GetICVarFactory"));
    if (!getFactory) {
        fprintf(stderr, "[FragFX] VStdLib_GetICVarFactory not found\n");
        return false;
    }
    void *cvar = getFactory()("VEngineCvar007", nullptr);
    if (!cvar) {
        fprintf(stderr, "[FragFX] VEngineCvar007 not available\n");
        return false;
    }
    sdk::ConCommandBase::dllId = sdk::VCall<int>(cvar, sdk::kAllocateDLLIdentifier);

    for (auto &c : kCommands) {
        auto *command = new Command(c.name, c.help, c.run);
        sdk::VCall<void>(cvar, sdk::kRegisterConCommand, static_cast<sdk::ConCommandBase *>(command), 0);
        if (sdk::VCall<void *>(cvar, sdk::kFindCommand, c.name) != command) {
            fprintf(stderr, "[FragFX] command registration failed\n");
            return false;
        }
    }
    return true;
}

bool Run(const std::string &line, std::string &problem) {
    sdk::CCommand args;
    const std::string name = line.substr(0, line.find_first_of(" \t"));
    for (auto &c : kCommands)
        if (name == c.name) {
            problem = Split(line, args) ? c.run(args) : "this is too long for a command";
            return true;
        }
    return false;
}

}
