#include "killrules.h"
#include "text.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace killrules {

const char *const kRoleNames[] = {"killer", "victim", "helper"};
const char *const kFlagNames[] = {"headshot", "wall", "noscope", "smoke", "blind", "flash", "dominated", "revenge", "wipe"};

namespace {

constexpr double kLeastSeconds = 0.1, kMostSeconds = 3600;
constexpr size_t kLongestText = 100;

enum class Type { Unknown, Player, PlayerPattern, Weapon, WeaponPattern, Text, YesNo, Seconds };

Type TypeOf(const std::string &name, bool fake) {
    for (const std::string role : kRoleNames) {
        if (name == role) return fake ? Type::Player : Type::PlayerPattern;
        if (name == role + "-name") return Type::Text;
        if (name == "mark-" + role) return Type::YesNo;
        if (!fake && name == "set-" + role) return Type::Player;
    }
    for (const std::string flag : kFlagNames)
        if (name == flag || (!fake && name == "set-" + flag)) return Type::YesNo;
    if (name == "seconds") return Type::Seconds;
    if (name == "weapon") return fake ? Type::Weapon : Type::WeaponPattern;
    if (!fake && name == "set-weapon") return Type::Weapon;
    if (!fake && (name == "show" || name == "continue")) return Type::YesNo;
    return Type::Unknown;
}

bool IsCondition(const std::string &name) {
    auto is = [&](const char *word) { return name == word; };
    return is("weapon") || std::any_of(kRoleNames, kRoleNames + kRoles, is) || std::any_of(kFlagNames, kFlagNames + kFlags, is);
}

bool IsWeapon(const std::string &name, const char *others) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [&](char c) {
        return isalnum(static_cast<unsigned char>(c)) || (c && std::string(others).find(c) != std::string::npos);
    });
}

// `!` in front turns a condition around.
bool TakeNot(std::string &value) {
    const bool negated = value[0] == '!';
    if (negated) value.erase(0, 1);
    return negated;
}

// What the value must be, or an empty text if it is fine.
std::string Refuse(Type type, std::string value) {
    Who who;
    double seconds;
    if (value.size() > kLongestText) return "shorter";
    if (std::any_of(value.begin(), value.end(), [](unsigned char c) { return c < 0x20; })) return "a text in one line";
    switch (type) {
    case Type::YesNo: return value == "yes" || value == "no" ? "" : "yes or no";
    case Type::Seconds: return ReadSeconds(value, seconds) ? "" : "a number from 0.1 to 3600";
    case Type::Weapon: return IsWeapon(value, "_-") ? "" : "the name of a weapon, like ak47";
    case Type::WeaponPattern:
        TakeNot(value);
        return IsWeapon(value, "_-*") ? "" : "the name of a weapon, like ak47 or knife*";
    case Type::PlayerPattern:
        TakeNot(value);
        if (value == "*") return "";
        [[fallthrough]];
    case Type::Player:
        return ReadWho(value, who) ? "" : "a player: a SteamID64, #<number in the match>, key:<spectator key>, watched or none";
    case Type::Text:
    case Type::Unknown: break;
    }
    return "";
}

const std::string *Value(const Options &options, const std::string &name) {
    for (const auto &[key, value] : options)
        if (key == name) return &value;
    return nullptr;
}
bool Says(const Options &options, const std::string &name, const char *answer) {
    const std::string *value = Value(options, name);
    return value && *value == answer;
}

bool Read(const std::string &words, bool fake, Options &options, std::string &error) {
    Options changed = options;
    for (const std::string &word : text::Words(words)) {
        const size_t equals = word.find('=');
        const bool out = equals == std::string::npos && word[0] == '-';
        const std::string name = out ? word.substr(1) : word.substr(0, equals);
        const Type type = TypeOf(name, fake);
        if (type == Type::Unknown) return error = "unknown option '" + name + "'", false;
        if (!out && equals == std::string::npos) return error = name + " needs a value, like " + name + "=...", false;
        const auto old = std::find_if(changed.begin(), changed.end(), [&](auto &o) { return o.first == name; });
        if (out) {
            if (old != changed.end()) changed.erase(old);
            continue;
        }
        const std::string value = word.substr(equals + 1), expected = Refuse(type, value);
        if (!expected.empty()) return error = name + " must be " + expected, false;
        if (old != changed.end()) old->second = value;
        else changed.push_back({name, value});
    }
    options = changed;
    return true;
}

bool Matches(const Options &rule, const Kill &kill, const Find &find) {
    for (const auto &[name, written] : rule) {
        std::string value = written;
        for (int r = 0; r < kRoles; r++) {
            if (name != kRoleNames[r]) continue;
            const bool negated = TakeNot(value);
            Who who;
            const bool fits = value == "*" || (ReadWho(value, who) && find(who) == kill.players[r]);
            if (fits == negated) return false;
        }
        for (int f = 0; f < kFlags; f++)
            if (name == kFlagNames[f] && (value == "yes") != kill.flags[f]) return false;
        if (name == "weapon") {
            const bool negated = TakeNot(value);
            if (text::Fits(value, kill.weapon) == negated) return false;
        }
    }
    return true;
}

// The prefix is what stands before the names of players, weapon and icons: "set-" in rules, nothing in made-up kills.
void Take(const Options &options, const std::string &prefix, const Find &find, Change &change) {
    for (const auto &[name, value] : options) {
        for (int r = 0; r < kRoles; r++) {
            const std::string role = kRoleNames[r];
            Who who;
            if (name == prefix + role && ReadWho(value, who)) {
                if (const int number = find(who); number >= 0) change.players[r] = number;
            } else if (name == role + "-name") change.names[r] = value;
            else if (name == "mark-" + role) change.marks[r] = value == "yes";
        }
        for (int f = 0; f < kFlags; f++)
            if (name == prefix + kFlagNames[f]) change.flags[f] = value == "yes";
        if (name == prefix + "weapon") change.weapon = value;
        if (double seconds; name == "seconds" && ReadSeconds(value, seconds)) change.seconds = seconds;
        if (name == "show") change.show = value == "yes";
    }
}

} // namespace

bool ReadWho(const std::string &text, Who &who) {
    auto number = [&](size_t from, size_t most) {
        const std::string digits = text.substr(from);
        who.value = strtoull(digits.c_str(), nullptr, 10);
        return !digits.empty() && digits.size() <= most && digits.find_first_not_of("0123456789") == std::string::npos;
    };
    if (text == "none") return who = {}, true;
    if (text == "watched") return who = {Who::kWatched, 0}, true;
    if (text[0] == '#') return who.kind = Who::kNumber, number(1, 5) && who.value > 0;
    if (!text.compare(0, 4, "key:")) return who.kind = Who::kKey, number(4, 1);
    who.kind = Who::kSteamId;
    return text.size() == 17 && number(0, 17) && who.value > kFirstSteamId && who.value <= kFirstSteamId + UINT32_MAX;
}

bool ReadSeconds(const std::string &text, double &seconds) {
    return text::ReadNumber(text, seconds) && seconds >= kLeastSeconds && seconds <= kMostSeconds;
}

bool ReadRule(const std::string &words, Options &rule, std::string &error) {
    Options changed = rule;
    if (!Read(words, false, changed, error)) return false;
    if (std::all_of(changed.begin(), changed.end(), [](auto &o) { return IsCondition(o.first) || o.first == "continue"; }))
        return error = "a rule must say what to change, like show=no", false;
    rule = changed;
    return true;
}

bool ReadFake(const std::string &words, Options &fake, std::string &error) {
    Options changed = fake;
    if (!Read(words, true, changed, error)) return false;
    for (const char *needed : {"victim", "weapon"})
        if (!Value(changed, needed) || Says(changed, needed, "none")) return error = std::string("a made-up kill needs ") + needed + "=...", false;
    fake = changed;
    return true;
}

std::string Write(const Options &options) {
    std::string words;
    for (const auto &[name, value] : options) {
        const bool plain = !value.empty() && value.find(' ') == std::string::npos;
        words += (words.empty() ? "" : " ") + name + "=" + (plain ? value : "\"" + value + "\"");
    }
    return words;
}

Change Apply(const std::vector<Options> &rules, const Kill &kill, const Find &find) {
    Change change;
    for (size_t i = 0; i < rules.size(); i++) {
        if (!Matches(rules[i], kill, find)) continue;
        Take(rules[i], "set-", find, change);
        change.rule = int(i + 1);
        if (!Says(rules[i], "continue", "yes")) break;
    }
    return change;
}

bool MakeUp(const Options &fake, const Find &find, Change &kill, std::string &error) {
    for (const char *role : kRoleNames) {
        const std::string *value = Value(fake, role);
        Who who;
        if (value && ReadWho(*value, who) && find(who) < 0)
            return error = std::string(role) + ": " + *value + " is not in the match now. afx_killfeed players shows who is.", false;
    }
    Take(fake, "", find, kill);
    return true;
}

} // namespace killrules
