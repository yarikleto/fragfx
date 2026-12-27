#include "killfeed.h"
#include "console.h"
#include "engine.h"
#include "text.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {

using namespace killrules;

constexpr const char *kUsage = "Usage: afx_killfeed player <player>\n       afx_killfeed all\n       afx_killfeed keep on|off\n"
                               "       afx_killfeed mark <player>|none\n       afx_killfeed seconds|own-seconds <number>|default\n"
                               "       afx_killfeed rule add <option>=<value> ...\n"
                               "       afx_killfeed rule edit <number> <option>=<value> ...\n"
                               "       afx_killfeed rule move <number> <number>\n       afx_killfeed rule remove <number>\n"
                               "       afx_killfeed rule list|clear\n       afx_killfeed fake <option>=<value> ...\n"
                               "       afx_killfeed players\n       afx_killfeed numbers on|only|off\n       afx_killfeed debug on|off";
constexpr const char *kUnsupported = "the kill feed cannot be changed in this game version";
constexpr size_t kMostSeen = 30;

killfeed::Choice g_choice;
bool g_blocked = false, g_debug = false;
std::string g_numbers = "off";
std::deque<killfeed::Seen> g_seen;

int FindIn(const std::vector<engine::Player> &players, const Who &who) {
    if (who.kind == Who::kNobody) return 0;
    const int watched = who.kind == Who::kWatched ? engine::GetWatchedUserId() : 0;
    for (const engine::Player &p : players)
        switch (who.kind) {
        case Who::kSteamId: if (p.steamId == who.value) return p.userId; break;
        case Who::kNumber: if (p.userId == int(who.value)) return p.userId; break;
        case Who::kKey: if (p.key == int(who.value)) return p.userId; break;
        case Who::kWatched: if (p.userId == watched) return p.userId; break;
        case Who::kNobody: break;
        }
    return -1;
}

void Describe(const killfeed::Seen &seen) {
    std::string line;
    for (int r = 0; r < kRoles; r++)
        if (seen.players[r].number) line += std::string(kRoleNames[r]) + " #" + std::to_string(seen.players[r].number) + " " + seen.players[r].name + ", ";
    line += "weapon " + seen.kill.weapon;
    for (int f = 0; f < kFlags; f++)
        if (seen.kill.flags[f]) line += std::string(", ") + kFlagNames[f];
    if (seen.rule) line += ", rule " + std::to_string(seen.rule);
    console::Print("kill at tick %d: %s%s\n", seen.tick, line.c_str(), seen.shown ? "" : ", hidden");
}

void Remember(const Kill &kill, const Change &change, const std::vector<engine::Player> &players) {
    static int id = 0;
    killfeed::Seen seen{++id, engine::GetDemo().tick, {}, kill, change.show, change.rule};
    for (int r = 0; r < kRoles; r++) {
        seen.players[r] = {kill.players[r], 0, ""};
        for (const engine::Player &p : players)
            if (p.userId == kill.players[r]) seen.players[r] = {p.userId, p.steamId, p.name};
    }
    // After a jump back, the kills from there on come again.
    while (!g_seen.empty() && g_seen.back().tick > seen.tick) g_seen.pop_back();
    if (g_seen.size() == kMostSeen) g_seen.pop_front();
    if (g_debug) Describe(seen);
    g_seen.push_back(std::move(seen));
}

Change OnKill(const Kill &kill) {
    Change change;
    if (g_blocked) return change.show = false, change;
    const std::vector<engine::Player> players = engine::GetPlayers();
    auto steamId = [&](int number) {
        for (const engine::Player &p : players)
            if (p.userId == number) return p.steamId;
        return uint64_t(0);
    };
    if (g_choice.player && steamId(kill.players[kKiller]) != g_choice.player) change.show = false;
    else change = Apply(g_choice.rules, kill, [&](const Who &who) { return FindIn(players, who); });

    for (int r = 0; r < kRoles; r++) {
        const int number = change.players[r].value_or(kill.players[r]);
        const uint64_t player = steamId(number);
        if ((g_choice.player || g_choice.mark) && !change.marks[r])
            change.marks[r] = player && (player == g_choice.player || player == g_choice.mark);
        if (g_numbers == "off" || !number || change.names[r]) continue;
        const auto found = std::find_if(players.begin(), players.end(), [&](const engine::Player &p) { return p.userId == number; });
        change.names[r] = "#" + std::to_string(number) + (g_numbers == "on" && found != players.end() ? " " + found->name : "");
    }
    Remember(kill, change, players);
    return change;
}
engine::KillSeconds Seconds() { return {g_choice.seconds, g_choice.ownSeconds}; }
bool Expires() { return !g_choice.keep; }

bool Hook() {
    static bool hooked = false;
    return hooked || (hooked = engine::HookKills({OnKill, Seconds, Expires}));
}

// A player is remembered by SteamID64, so that the choice stays right when the teams change sides.
std::string ReadPerson(const std::string &name, uint64_t &player) {
    Who who;
    if (!ReadWho(name, who)) return "the player must be a SteamID64 like 76561198000000000, #<number in the match>, key:<spectator key> or watched.";
    if (who.kind == Who::kSteamId || who.kind == Who::kNobody) return player = who.value, "";
    const std::vector<engine::Player> players = engine::GetPlayers();
    const int number = FindIn(players, who);
    for (const engine::Player &p : players)
        if (p.userId == number) return (player = p.steamId) ? "" : "bots cannot be chosen here. Use a rule: afx_killfeed rule add killer=" + name + " mark-killer=yes";
    return name + " is not in the match now. afx_killfeed players shows who is.";
}

std::string Shown(double seconds) {
    char text[32];
    snprintf(text, sizeof text, "%g seconds", seconds);
    return seconds ? text : "default";
}

void PrintChoice() {
    const killfeed::Choice &c = g_choice;
    console::Print("afx_killfeed: kills of %s, %s\n", c.player ? std::to_string(c.player).c_str() : "everybody",
                   c.keep ? "they stay" : "they disappear after a few seconds");
    console::Print("mark %s, seconds %s, own-seconds %s, numbers %s, rules: %zu\n", c.mark ? std::to_string(c.mark).c_str() : "none",
                   Shown(c.seconds).c_str(), Shown(c.ownSeconds).c_str(), g_numbers.c_str(), c.rules.size());
}

void PrintPlayers() {
    const std::vector<engine::Player> players = engine::GetPlayers();
    if (players.empty()) console::Print("nobody is in a match now\n");
    for (const engine::Player &p : players)
        console::Print("#%-4d %-6s %-18s %s\n", p.userId, p.key < 0 ? "" : ("key:" + std::to_string(p.key)).c_str(),
                       p.steamId ? std::to_string(p.steamId).c_str() : "bot", p.name.c_str());
}

bool ReadPlace(const std::string &text, size_t &place) {
    char *end = nullptr;
    const unsigned long number = strtoul(text.c_str(), &end, 10);
    if (text.empty() || *end || !number || number > g_choice.rules.size()) return false;
    return place = number - 1, true;
}

std::string RuleCommand(const std::vector<std::string> &words, const std::string &line, killfeed::Choice &choice) {
    const std::string verb = words.size() > 1 ? words[1] : "";
    std::vector<Options> &rules = choice.rules;
    std::string error;
    size_t place = 0, target = 0;
    if (verb == "list" && words.size() == 2) {
        if (rules.empty()) console::Print("there are no rules\n");
        for (size_t i = 0; i < rules.size(); i++) console::Print("%zu: %s\n", i + 1, Write(rules[i]).c_str());
    } else if (verb == "clear" && words.size() == 2) {
        rules.clear();
    } else if (verb == "add" && words.size() > 2) {
        Options rule;
        if (!ReadRule(text::After(line, 2), rule, error)) return error;
        rules.push_back(rule);
    } else if ((verb == "edit" && words.size() > 3) || (verb == "remove" && words.size() == 3) || (verb == "move" && words.size() == 4)) {
        if (!ReadPlace(words[2], place) || (verb == "move" && !ReadPlace(words[3], target)))
            return "there is no rule with this number. afx_killfeed rule list shows them.";
        if (verb == "edit" && !ReadRule(text::After(line, 3), rules[place], error)) return error;
        const Options rule = rules[place];
        if (verb != "edit") rules.erase(rules.begin() + long(place));
        if (verb == "move") rules.insert(rules.begin() + long(target), rule);
    } else return kUsage;
    return "";
}

} // namespace

namespace killfeed {

bool Set(const Choice &choice, std::string &error) {
    const bool usual = !choice.player && !choice.mark && !choice.keep && !choice.seconds && !choice.ownSeconds && choice.rules.empty();
    if (!usual && !Hook()) return error = kUnsupported, false;
    g_choice = choice;
    return true;
}

const Choice &Now() { return g_choice; }
void Block(bool on) { g_blocked = on && Hook(); }

bool ShowFake(const Options &fake, std::string &error) {
    if (!Hook()) return error = kUnsupported, false;
    const std::vector<engine::Player> players = engine::GetPlayers();
    Change kill;
    if (!MakeUp(fake, [&](const Who &who) { return FindIn(players, who); }, kill, error)) return false;
    engine::ShowKill(kill);
    return true;
}

bool Watch() { return Hook(); }
const std::deque<Seen> &Last() { return g_seen; }
const char *Numbers() { return g_numbers.c_str(); }

std::string Command(const sdk::CCommand &args) {
    const std::string line = args.AllArgs();
    const std::vector<std::string> words = text::Words(line);
    const std::string verb = words.empty() ? "" : words[0], value = words.size() == 2 ? words[1] : "";
    Choice choice = g_choice;
    std::string error;
    if (words.empty()) return PrintChoice(), "";
    if (verb == "rule") {
        error = RuleCommand(words, line, choice);
    } else if (verb == "all" && words.size() == 1) {
        choice.player = 0;
    } else if (verb == "players" && words.size() == 1) {
        return PrintPlayers(), "";
    } else if (verb == "fake" && words.size() > 1) {
        Options fake;
        if (ReadFake(text::After(line, 1), fake, error)) ShowFake(fake, error);
        return error;
    } else if (value.empty()) {
        return kUsage;
    } else if (verb == "player" && value != "none") {
        error = ReadPerson(value, choice.player);
    } else if (verb == "mark") {
        error = ReadPerson(value, choice.mark);
    } else if (verb == "keep" && (value == "on" || value == "off")) {
        choice.keep = value == "on";
    } else if (verb == "seconds" || verb == "own-seconds") {
        double &seconds = verb == "seconds" ? choice.seconds : choice.ownSeconds;
        if (value == "default") seconds = 0;
        else if (!ReadSeconds(value, seconds)) return verb + " must be a number from 0.1 to 3600, or default.";
    } else if ((verb == "numbers" && (value == "on" || value == "only" || value == "off")) || (verb == "debug" && (value == "on" || value == "off"))) {
        if (value != "off" && !Hook()) return kUnsupported;
        if (verb == "debug") g_debug = value == "on";
        else g_numbers = value;
        return "";
    } else return kUsage;
    if (error.empty()) Set(choice, error);
    return error;
}

} // namespace killfeed
