#include "looks.h"
#include "text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace looks {
namespace {

constexpr size_t kLongestText = 200;
constexpr const char *kForWhat[] = {"part", "material", "group", "shader", "model", "player", "team"};
constexpr const char *kHow[] = {"look", "color", "tint", "opacity", "swap"};
const std::vector<std::string> kShown = {"show", "hide", "cover"};

int IndexOf(const std::vector<std::string> &words, const std::string &word) {
    const auto at = std::find(words.begin(), words.end(), word);
    return at == words.end() ? -1 : int(at - words.begin());
}

template <typename Words> std::string Join(const Words &words) {
    std::string all;
    for (const std::string &word : words) all += (all.empty() ? "" : ", ") + word;
    return all;
}

// These signs keep rules and layers apart when they are sent in one line.
bool IsText(const std::string &text, const char *others = "") {
    return !text.empty() && text.size() <= kLongestText &&
           std::none_of(text.begin(), text.end(), [&](unsigned char c) { return c < 0x20 || c == 0x7f || strchr("\"[]|", c) || strchr(others, c); });
}

bool ReadColor(const std::string &text, Color &color) {
    if (text.size() != 7 || text[0] != '#' || text.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return false;
    const long all = strtol(text.c_str() + 1, nullptr, 16);
    color = {double(all >> 16) / 255, double(all >> 8 & 255) / 255, double(all & 255) / 255};
    return true;
}
std::string WriteColor(const Color &color) {
    char text[8];
    auto byte = [](double part) { return unsigned(std::lround(part * 255)) & 255; };
    snprintf(text, sizeof text, "#%02x%02x%02x", byte(color.red), byte(color.green), byte(color.blue));
    return text;
}

std::string WriteWho(const killrules::Who &who) {
    using Who = killrules::Who;
    const std::string number = std::to_string(who.value);
    return who.kind == Who::kWatched ? "watched" : who.kind == Who::kNumber ? "#" + number : who.kind == Who::kKey ? "key:" + number : number;
}

std::string *TextOf(Rule &rule, const std::string &name) {
    if (name == "material") return &rule.material;
    if (name == "group") return &rule.group;
    if (name == "shader") return &rule.shader;
    if (name == "model") return &rule.model;
    return name == "swap" ? &rule.swap : nullptr;
}

std::string Value(const Rule &rule, const std::string &name) {
    if (const std::string *text = TextOf(const_cast<Rule &>(rule), name)) return *text;
    if (name == "part") return rule.part ? materials::PartNames()[size_t(*rule.part)] : "";
    if (name == "player") return rule.player ? WriteWho(*rule.player) : "";
    if (name == "team") return rule.team == Team::Any ? "" : rule.team == Team::Terrorists ? "t" : "ct";
    if (name == "color") return rule.color ? WriteColor(*rule.color) : "";
    if (name == "tint") return rule.tint ? WriteColor(*rule.tint) : "";
    if (name == "opacity") return rule.opacity < 1 ? WriteNumber(rule.opacity) : "";
    return rule.shown == Shown::Show && rule.ChangesColors() ? "" : kShown[size_t(rule.shown)];
}

// What the value must be, or an empty text if it is taken.
std::string Take(Rule &rule, const std::string &name, const std::string &value) {
    if (std::string *text = TextOf(rule, name)) {
        if (!IsText(value, name == "swap" ? "* " : "")) return name == "swap" ? "the name of a material, without *" : "a name, with * for any text";
        return *text = value, "";
    }
    if (name == "part") {
        const int part = IndexOf(materials::PartNames(), value);
        if (part < 0) return "one of: " + Join(materials::PartNames());
        rule.part = materials::Part(part);
    } else if (name == "look") {
        const int shown = IndexOf(kShown, value);
        if (shown < 0) return "one of: " + Join(kShown);
        rule.shown = Shown(shown);
    } else if (name == "player") {
        killrules::Who who;
        if (!killrules::ReadWho(value, who) || who.kind == killrules::Who::kNobody)
            return "a player: a SteamID64, #<number in the match>, key:<spectator key> or watched";
        rule.player = who;
    } else if (name == "team") {
        if (value != "t" && value != "ct") return "t or ct";
        rule.team = value == "t" ? Team::Terrorists : Team::CounterTerrorists;
    } else if (name == "opacity") {
        double number;
        if (!text::ReadNumber(value, number) || number < 0 || number > 1) return "a number from 0 to 1";
        rule.opacity = number;
    } else {
        Color color;
        if (!ReadColor(value, color)) return "a color like #ff8000";
        (name == "color" ? rule.color : rule.tint) = color;
    }
    return "";
}

void TakeOut(Rule &rule, const std::string &name) {
    if (std::string *text = TextOf(rule, name)) text->clear();
    else if (name == "part") rule.part.reset();
    else if (name == "player") rule.player.reset();
    else if (name == "team") rule.team = Team::Any;
    else if (name == "look") rule.shown = Shown::Show;
    else if (name == "color") rule.color.reset();
    else if (name == "tint") rule.tint.reset();
    else rule.opacity = 1;
}

bool Change(Rule &rule, const std::vector<std::string> &words, size_t first, Allowed allowed, std::string &error) {
    std::vector<std::string> names(std::begin(kForWhat), std::end(kForWhat));
    names.insert(names.end(), std::begin(kHow), std::end(kHow));
    Rule changed = rule;
    for (size_t i = first; i < words.size(); i++) {
        const std::string &word = words[i];
        const size_t equals = word.find('=');
        const bool out = equals == std::string::npos && word[0] == '-';
        const std::string name = out ? word.substr(1) : word.substr(0, equals);
        if (IndexOf(names, name) < 0) return error = "unknown option '" + name + "'. There are: " + Join(names), false;
        if (out) {
            TakeOut(changed, name);
            continue;
        }
        if (equals == std::string::npos) return error = name + " needs a value, like " + name + "=...", false;
        const std::string expected = Take(changed, name, word.substr(equals + 1));
        if (!expected.empty()) return error = name + " must be " + expected, false;
    }
    if (allowed == Allowed::Shown && changed.ChangesColors())
        return error = "rules of a mask or depth layer can only show, hide or cover: look=show, look=hide or look=cover", false;
    if (changed.color && changed.tint) return error = "a rule can have a color or a tint, not both", false;
    return rule = changed, true;
}

bool ReadPlace(const Rules &rules, const std::string &text, size_t &place, std::string &error) {
    if (rules.empty()) return error = "this layer has no rules", false;
    double number;
    if (!text::ReadNumber(text, number) || number < 1 || number > double(rules.size()) || number != std::floor(number))
        return error = "the number of a rule must be from 1 to " + std::to_string(rules.size()), false;
    return place = size_t(number) - 1, true;
}

auto Fields(const killrules::Who &who) { return std::make_pair(int(who.kind), who.value); }
bool Same(const std::optional<Color> &a, const std::optional<Color> &b) {
    return a.has_value() == b.has_value() && (!a || (a->red == b->red && a->green == b->green && a->blue == b->blue));
}
bool Same(const Rule &a, const Rule &b) {
    return a.part == b.part && a.material == b.material && a.group == b.group && a.shader == b.shader && a.model == b.model && a.team == b.team &&
           a.player.has_value() == b.player.has_value() && (!a.player || Fields(*a.player) == Fields(*b.player)) && a.shown == b.shown &&
           Same(a.color, b.color) && Same(a.tint, b.tint) && a.opacity == b.opacity && a.swap == b.swap;
}

} // namespace

bool Edit(Rules &rules, const std::vector<std::string> &words, Allowed allowed, std::string &error) {
    const std::string verb = words.empty() ? "" : words[0];
    error.clear();
    if (allowed == Allowed::None && (verb == "add" || verb == "edit")) return error = "a hud layer has no rules, because they are for things in the match", false;
    size_t place = 0, to = 0;
    if (verb == "add" && words.size() > 1) {
        if (rules.size() == kMostRules) return error = "a layer can have at most " + std::to_string(kMostRules) + " rules", false;
        Rule rule;
        if (!Change(rule, words, 1, allowed, error)) return false;
        return rules.push_back(rule), true;
    }
    if (verb == "edit" && words.size() > 2) return ReadPlace(rules, words[1], place, error) && Change(rules[place], words, 2, allowed, error);
    if (verb == "remove" && words.size() == 2) {
        if (!ReadPlace(rules, words[1], place, error)) return false;
        return rules.erase(rules.begin() + long(place)), true;
    }
    if (verb == "move" && words.size() == 3) {
        if (!ReadPlace(rules, words[1], place, error) || !ReadPlace(rules, words[2], to, error)) return false;
        const Rule moved = rules[place];
        rules.erase(rules.begin() + long(place));
        return rules.insert(rules.begin() + long(to), moved), true;
    }
    if (verb == "clear" && words.size() == 1) return rules.clear(), true;
    return false;
}

std::vector<std::pair<std::string, std::string>> Options(const Rule &rule) {
    std::vector<std::pair<std::string, std::string>> options;
    auto add = [&](const char *name) {
        const std::string value = Value(rule, name);
        if (!value.empty()) options.push_back({name, value});
    };
    for (const char *name : kForWhat) add(name);
    for (const char *name : kHow) add(name);
    return options;
}

std::string Write(const Rule &rule) {
    std::string words;
    for (const auto &[name, value] : Options(rule)) {
        const char *quote = value.find(' ') == std::string::npos ? "" : "\"";
        words += (words.empty() ? "" : " ") + name + "=" + quote + value + quote;
    }
    return words;
}

bool Fits(const Rule &rule, materials::Part part, const char *name, const char *group, const char *shader) {
    const bool isFigure = rule.part == materials::Part::Figures && (part == materials::Part::Outlines || materials::ClassOf(name, group, shader) == materials::Class::Figure);
    if (part == materials::Part::None || (rule.part && *rule.part != part && !isFigure)) return false;
    auto fits = [](const std::string &pattern, const char *text) { return pattern.empty() || text::Fits(pattern, text); };
    return fits(rule.material, name) && fits(rule.group, group) && fits(rule.shader, shader);
}

bool ReadVariable(const std::string &name, const std::string &value, Variables &into, std::string &error) {
    static const char *const kPrefixes[] = {"mat_", "r_", "fog_", "cl_", "glow_"};
    // The game would begin its graphics anew in the middle of a picture.
    static const std::vector<std::string> kNever = {"mat_queue_mode", "mat_dxlevel", "mat_hdr_level", "mat_antialias", "mat_aaquality", "mat_vsync", "mat_picmip"};
    const bool isName = name.size() <= kLongestText && name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
    if (!isName || std::none_of(std::begin(kPrefixes), std::end(kPrefixes), [&](const char *prefix) { return !name.compare(0, strlen(prefix), prefix); }))
        return error = "'" + name + "' is not a variable of the picture. Their names begin with mat_, r_, fog_, cl_ or glow_", false;
    if (IndexOf(kNever, name) >= 0) return error = name + " cannot change while a picture is drawn", false;
    double number;
    if (!text::ReadNumber(value, number) || std::fabs(number) > 1e9) return error = name + " needs a number, like " + name + "=0", false;
    const auto old = std::find_if(into.begin(), into.end(), [&](const auto &variable) { return variable.first == name; });
    if (old != into.end()) return old->second = number, true;
    if (into.size() == kMostVariables) return error = "there can be at most " + std::to_string(kMostVariables) + " variables", false;
    return into.push_back({name, number}), true;
}

bool ReadVariables(const std::string &text, Variables &into, std::string &error) {
    Variables read;
    for (size_t from = 0; text != "none" && from <= text.size();) {
        const size_t comma = std::min(text.find(',', from), text.size());
        const std::string one = text.substr(from, comma - from);
        const size_t equals = one.find('=');
        if (equals == std::string::npos) return error = "variables must be none, or written like mat_postprocess_enable=0,r_drawdecals=0", false;
        if (!ReadVariable(one.substr(0, equals), one.substr(equals + 1), read, error)) return false;
        from = comma + 1;
    }
    return into = read, true;
}

std::string Write(const Variables &variables) {
    std::string all;
    for (const auto &[name, value] : variables) all += (all.empty() ? "" : ",") + name + "=" + WriteNumber(value);
    return all.empty() ? "none" : all;
}

std::string WriteNumber(double value) {
    char digits[32];
    snprintf(digits, sizeof digits, "%.6g", value);
    std::replace(digits, digits + strlen(digits), ',', '.'); // the game may have set another decimal separator
    return digits;
}

bool Same(const Look &a, const Look &b) {
    auto blur = [](const Look &look) { return std::vector<double>{look.sharpFrom, look.sharpTo, look.blurredUntil, look.blurredFrom, look.blurSize}; };
    return a.bloom == b.bloom && a.hiddenParts == b.hiddenParts && a.smokeVeil == b.smokeVeil && a.blur == b.blur && (!a.blur || blur(a) == blur(b)) &&
           a.variables == b.variables && a.rules.size() == b.rules.size() &&
           std::equal(a.rules.begin(), a.rules.end(), b.rules.begin(), [](const Rule &one, const Rule &other) { return Same(one, other); });
}

bool KeepsWorld(const Look &look) {
    Look rest = look;
    rest.rules.clear();
    return Same(rest, {}) &&
           std::all_of(look.rules.begin(), look.rules.end(), [](const Rule &rule) {
               if (rule.shown == Shown::Cover) return false;
               return rule.player || rule.team != Team::Any || (rule.part && (materials::IsFigure(*rule.part) || *rule.part == materials::Part::Outlines));
           });
}

} // namespace looks
