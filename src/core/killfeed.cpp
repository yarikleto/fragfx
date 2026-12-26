#include "killfeed.h"
#include "console.h"
#include "engine.h"
#include <algorithm>
#include <cstdlib>

namespace {

constexpr const char *kUsage = "Usage: afx_killfeed player <steamid64>\n       afx_killfeed all\n       afx_killfeed keep on|off";

killfeed::Choice g_choice;
bool g_blocked = false;

engine::Kill Shows(int killer) {
    using engine::Kill;
    if (g_blocked) return Kill::Hidden;
    if (!g_choice.player) return Kill::Shown;
    const auto players = engine::GetPlayers();
    const bool chosen = std::any_of(players.begin(), players.end(),
                                    [&](const engine::Player &p) { return p.userId == killer && p.steamId == g_choice.player; });
    return chosen ? Kill::Marked : Kill::Hidden;
}
bool Expires() { return !g_choice.keep; }

bool ReadPlayer(const std::string &text, uint64_t &player) {
    if (text.size() != 17 || text.find_first_not_of("0123456789") != std::string::npos) return false;
    player = strtoull(text.c_str(), nullptr, 10);
    return player > engine::kFirstSteamId && player <= engine::kFirstSteamId + UINT32_MAX;
}

} // namespace

namespace killfeed {

bool Set(const Choice &choice, std::string &error) {
    static bool hooked = false;
    const bool usual = !choice.player && !choice.keep;
    if (!usual && !hooked && !(hooked = engine::HookKills(Shows, Expires)))
        return error = "the kill feed cannot be changed in this game version", false;
    g_choice = choice;
    return true;
}

const Choice &Now() { return g_choice; }
void Block(bool on) { g_blocked = on; }

std::string Command(const sdk::CCommand &args) {
    Choice choice = g_choice;
    const std::string verb = args.Arg(1), value = args.Arg(2);
    std::string error;
    if (args.argc == 1) {
        console::Print("afx_killfeed: kills of %s, %s\n", choice.player ? std::to_string(choice.player).c_str() : "everybody",
                       choice.keep ? "they stay" : "they disappear after a few seconds");
        return "";
    }
    if (verb == "all" && args.argc == 2) choice.player = 0;
    else if (verb == "player" && args.argc == 3) {
        if (!ReadPlayer(value, choice.player)) return "the player must be a SteamID64, like 76561198000000000.";
    } else if (verb == "keep" && args.argc == 3 && (value == "on" || value == "off")) choice.keep = value == "on";
    else return kUsage;
    Set(choice, error);
    return error;
}

} // namespace killfeed
