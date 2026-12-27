// Rules that hide or change kills in the kill feed. fragfx-core checks job files with them too, so nothing here may
// need the game.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace killrules {

constexpr uint64_t kFirstSteamId = 76561197960265728ull; // SteamID64 of account 0

enum Role { kKiller, kVictim, kHelper, kRoles };
enum Flag { kHeadshot, kWall, kNoscope, kSmoke, kBlind, kFlash, kDominated, kRevenge, kWipe, kFlags };
extern const char *const kRoleNames[kRoles];
extern const char *const kFlagNames[kFlags];

// Players are numbers in the match, 0 for nobody.
struct Kill {
    int players[kRoles] = {};
    std::string weapon;
    bool flags[kFlags] = {};
};

// What is shown instead of the real kill. What is not set stays as it is.
struct Change {
    bool show = true;
    std::optional<int> players[kRoles];
    std::optional<std::string> weapon, names[kRoles];
    std::optional<bool> flags[kFlags], marks[kRoles];
    std::optional<double> seconds;
    int rule = 0; // the last one that fitted, counted from 1
};

struct Who {
    enum Kind { kNobody, kSteamId, kNumber, kKey, kWatched } kind = kNobody;
    uint64_t value = 0;
};
bool ReadWho(const std::string &text, Who &who);
bool ReadSeconds(const std::string &text, double &seconds);

using Options = std::vector<std::pair<std::string, std::string>>;
// Changes the options as the words say: name=value sets one, -name takes one out. Leaves them alone if it fails.
bool ReadRule(const std::string &words, Options &rule, std::string &error);
bool ReadFake(const std::string &words, Options &fake, std::string &error);
std::string Write(const Options &options);

using Find = std::function<int(const Who &)>; // the number of a player in the match, or -1
Change Apply(const std::vector<Options> &rules, const Kill &kill, const Find &find);
bool MakeUp(const Options &fake, const Find &find, Change &kill, std::string &error);

} // namespace killrules
