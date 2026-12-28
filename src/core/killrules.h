#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace killrules {

constexpr uint64_t kFirstSteamId = 76561197960265728ull;

enum Role { kKiller, kVictim, kHelper, kRoles };
enum Flag { kHeadshot, kWall, kNoscope, kSmoke, kBlind, kFlash, kDominated, kRevenge, kWipe, kFlags };
extern const char *const kRoleNames[kRoles];
extern const char *const kFlagNames[kFlags];

struct Kill {
    int players[kRoles] = {};
    std::string weapon;
    bool flags[kFlags] = {};
};

struct Change {
    bool show = true;
    std::optional<int> players[kRoles];
    std::optional<std::string> weapon, names[kRoles];
    std::optional<bool> flags[kFlags], marks[kRoles];
    std::optional<double> seconds;
    int rule = 0;
};

struct Who {
    enum Kind { kNobody, kSteamId, kNumber, kKey, kWatched } kind = kNobody;
    uint64_t value = 0;
};
bool ReadWho(const std::string &text, Who &who);
bool ReadSeconds(const std::string &text, double &seconds);

using Options = std::vector<std::pair<std::string, std::string>>;
bool ReadRule(const std::string &words, Options &rule, std::string &error);
bool ReadFake(const std::string &words, Options &fake, std::string &error);
std::string Write(const Options &options);

using Find = std::function<int(const Who &)>;
Change Apply(const std::vector<Options> &rules, const Kill &kill, const Find &find);
bool MakeUp(const Options &fake, const Find &find, Change &kill, std::string &error);

}
