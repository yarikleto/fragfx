#include "mute.h"
#include "console.h"
#include "engine.h"
#include "playback.h"
#include <algorithm>
#include <cctype>

namespace {

struct Kind {
    const char *name;
    std::vector<const char *> files; // parts of the names of its files, in lower case
};
// The first kind that fits counts: the folder "radio" has a few radio messages, but mostly the announcer.
const Kind kKinds[] = {
    {"radio", {"player/vo/", "radio/legacy", "radio/radio_cutoff"}},
    {"announcer", {"radio/"}},
    {"music", {"music/"}},
    {"voice", {}},
};

std::vector<std::string> g_muted;

bool IsMuted(const char *kind) { return std::find(g_muted.begin(), g_muted.end(), kind) != g_muted.end(); }

bool Plays(const char *file) {
    if (g_muted.empty()) return true;
    std::string name = file;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return c == '\\' ? '/' : char(tolower(c)); });
    for (const Kind &kind : kKinds)
        for (const char *part : kind.files)
            if (name.find(part) != std::string::npos) return !IsMuted(kind.name);
    return true;
}

std::string List(const std::vector<std::string> &kinds) {
    std::string list;
    for (const std::string &kind : kinds) list += (list.empty() ? "" : ", ") + kind;
    return list;
}

} // namespace

namespace mute {

bool Set(const std::vector<std::string> &kinds, std::string &error) {
    static bool hooked = false;
    std::vector<std::string> all, muted;
    for (const Kind &kind : kKinds) {
        all.push_back(kind.name);
        if (std::find(kinds.begin(), kinds.end(), kind.name) != kinds.end()) muted.push_back(kind.name);
    }
    for (const std::string &kind : kinds)
        if (std::find(all.begin(), all.end(), kind) == all.end())
            return error = "unknown kind of sound '" + kind + "'. There are: " + List(all) + ".", false;
    if (!muted.empty() && !hooked && !(hooked = engine::HookSounds(Plays)))
        return error = "sounds cannot be muted in this game version.", false;
    g_muted = muted;
    playback::MuteVoices(IsMuted("voice"));
    return true;
}

const std::vector<std::string> &Now() { return g_muted; }

std::string Command(const sdk::CCommand &args) {
    std::string error;
    if (args.argc == 1) {
        console::Print("afx_mute: %s\n", g_muted.empty() ? "none" : List(g_muted).c_str());
        return "";
    }
    std::vector<std::string> kinds;
    for (int i = 1; i < args.argc; i++) kinds.push_back(args.Arg(i));
    if (kinds.size() == 1 && kinds[0] == "none") kinds.clear();
    Set(kinds, error);
    return error;
}

} // namespace mute
