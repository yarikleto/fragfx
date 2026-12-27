#include "layers.h"
#include "text.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace layers {
namespace {

const struct {
    const char *name;
    std::vector<std::string> settings;
} kKinds[] = {
    {"clean", {"record", "hud", "weapon"}},
    {"world", {"record", "hud"}},
    {"players", {"record", "weapon", "background", "alpha"}},
    {"hud", {"record", "background", "alpha"}},
    {"mask", {"record", "weapon"}},
    {"depth", {"record", "weapon", "near", "far", "curve", "as"}},
    {"world-depth", {"record", "near", "far", "curve", "as"}},
    {"players-depth", {"record", "weapon", "near", "far", "curve", "as"}},
};
const std::vector<std::string> kBackgrounds = {"clear", "black", "white", "green"}, kCurves = {"linear", "log", "inverse"},
                               kAlphas = {"straight", "premultiplied"}, kForms = {"video", "exr"}, kOnOff = {"off", "on"};
constexpr double kNearest = 1, kFarthest = 100000;
constexpr size_t kLongestName = 40;

std::string Join(const std::vector<std::string> &words) {
    std::string all;
    for (const std::string &word : words) all += (all.empty() ? "" : ", ") + word;
    return all;
}

int IndexOf(const std::vector<std::string> &words, const std::string &word) {
    const auto at = std::find(words.begin(), words.end(), word);
    return at == words.end() ? -1 : int(at - words.begin());
}

std::string Number(double value) {
    char digits[32];
    snprintf(digits, sizeof digits, "%.6g", value);
    std::replace(digits, digits + strlen(digits), ',', '.'); // the game may have set another decimal separator
    return digits;
}

bool *Switch(Layer &layer, const std::string &setting) {
    if (setting == "record") return &layer.record;
    if (setting == "hud") return &layer.hud;
    if (setting == "weapon") return &layer.weapon;
    if (setting == "alpha") return &layer.premultiplied;
    return setting == "as" ? &layer.exr : nullptr;
}

bool Change(Layer &layer, const std::string &setting, const std::string &value, std::string &error) {
    const std::vector<std::string> settings = SettingsOf(layer.kind), choices = Choices(setting);
    if (IndexOf(settings, setting) < 0)
        return error = std::string("a ") + KindName(layer.kind) + " layer has the settings " + Join(settings) + ", not '" + setting + "'", false;
    const int choice = IndexOf(choices, value);
    if (!choices.empty() && choice < 0) return error = setting + " must be one of: " + Join(choices), false;
    if (bool *on = Switch(layer, setting)) *on = choice;
    else if (setting == "background") layer.background = Background(choice);
    else if (setting == "curve") layer.curve = Curve(choice);
    else {
        double number;
        if (!text::ReadNumber(value, number) || number < kNearest || number > kFarthest)
            return error = setting + " must be a number from 1 to 100000", false;
        (setting == "near" ? layer.near : layer.far) = number;
    }
    return true;
}

bool IsRight(const Layer &layer, std::string &error) {
    if (layer.near < layer.far) return true;
    return error = "near must be smaller than far, but near is " + Number(layer.near) + " and far is " + Number(layer.far), false;
}

bool Same(const std::string &a, const std::string &b) {
    return a.find('*') == std::string::npos && text::Fits(a, b);
}

// The name becomes a part of the names of files.
bool IsName(const std::string &name) {
    return !name.empty() && name.size() <= kLongestName && name[0] != '.' && name[0] != ' ' && name.back() != ' ' && name.back() != '.' &&
           std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f || strchr("/\\:*?\"<>|", c); }) &&
           !Same(name, "all") && !Same(name, "none");
}

bool Add(List &list, const std::string &kind, const std::string &name, std::string &error) {
    const int found = IndexOf(KindNames(), kind);
    if (found < 0) return error = "unknown kind of layer '" + kind + "'. There are: " + Join(KindNames()), false;
    Layer layer{};
    layer.kind = Kind(found);
    layer.name = name.empty() ? kind : name;
    if (!IsName(layer.name))
        return error = "'" + name + "' cannot be the name of a layer. It becomes a part of the name of a file: at most 40 letters, digits, spaces or signs like - and _", false;
    if (Find(list, layer.name)) return error = "there is already a layer '" + layer.name + "'. Give this one another name", false;
    if (list.size() == kMost) return error = "there can be at most " + std::to_string(kMost) + " layers", false;
    list.push_back(layer);
    return true;
}

int Place(const List &list, const std::string &name, std::string &error) {
    std::vector<std::string> names;
    for (const Layer &layer : list) {
        if (Same(layer.name, name)) return int(names.size());
        names.push_back(layer.name);
    }
    error = names.empty() ? "there are no layers. Add one with afx_layer add <kind>" : "there is no layer '" + name + "'. There are: " + Join(names);
    return -1;
}

} // namespace

const char *KindName(Kind kind) { return kKinds[int(kind)].name; }
std::vector<std::string> KindNames() {
    std::vector<std::string> names;
    for (const auto &kind : kKinds) names.push_back(kind.name);
    return names;
}
bool IsDepth(Kind kind) { return kind == Kind::Depth || kind == Kind::WorldDepth || kind == Kind::PlayersDepth; }
bool IsTransparent(const Layer &layer) {
    return (layer.kind == Kind::Players || layer.kind == Kind::Hud) && layer.background == Background::Clear;
}

std::vector<std::string> SettingsOf(Kind kind) { return kKinds[int(kind)].settings; }

std::vector<std::string> Choices(const std::string &setting) {
    if (setting == "background") return kBackgrounds;
    if (setting == "curve") return kCurves;
    if (setting == "alpha") return kAlphas;
    if (setting == "as") return kForms;
    return setting == "near" || setting == "far" ? std::vector<std::string>{} : kOnOff;
}

std::string Value(const Layer &layer, const std::string &setting) {
    if (setting == "near") return Number(layer.near);
    if (setting == "far") return Number(layer.far);
    if (setting == "background") return kBackgrounds[size_t(layer.background)];
    if (setting == "curve") return kCurves[size_t(layer.curve)];
    const bool *on = Switch(const_cast<Layer &>(layer), setting);
    return on ? Choices(setting)[*on] : "";
}

const Layer *Find(const List &list, const std::string &name) {
    std::string ignored;
    const int place = Place(list, name, ignored);
    return place < 0 ? nullptr : &list[size_t(place)];
}

bool Edit(List &list, const std::vector<std::string> &words, std::string &error) {
    const std::string verb = words.empty() ? "" : words[0];
    if (verb == "add" && (words.size() == 2 || (words.size() == 3 && !words[2].empty()))) return Add(list, words[1], words.size() == 3 ? words[2] : "", error);
    if (verb == "remove" && words.size() == 2 && Same(words[1], "all")) return list.clear(), true;
    if (words.size() < 2 || (verb != "remove" && verb != "move" && verb != "set")) return error = "", false;
    const size_t needed = verb == "remove" ? 2 : verb == "move" ? 3 : 4;
    if (words.size() != needed) return error = "", false;
    const int place = Place(list, words[1], error);
    if (place < 0) return false;
    const auto at = list.begin() + place;
    if (verb == "remove") return list.erase(at), true;
    if (verb == "set") {
        Layer changed = *at;
        if (!Change(changed, words[2], words[3], error) || !IsRight(changed, error)) return false;
        return *at = changed, true;
    }
    double to;
    if (!text::ReadNumber(words[2], to) || to < 1 || to > double(list.size()) || to != int(to))
        return error = "the place must be a whole number from 1 to " + std::to_string(list.size()), false;
    const Layer moved = *at;
    list.erase(at);
    list.insert(list.begin() + int(to) - 1, moved);
    return true;
}

bool Read(List &list, const std::string &line, std::string &error) {
    const std::vector<std::string> words = text::Words(line);
    if (words.empty()) return error = "a layer needs a kind: " + Join(KindNames()), false;
    std::string name;
    std::vector<std::pair<std::string, std::string>> settings;
    for (size_t i = 1; i < words.size(); i++) {
        const size_t equals = words[i].find('=');
        if (equals == std::string::npos) return error = "'" + words[i] + "' needs a value, like " + words[i] + "=...", false;
        const std::string setting = words[i].substr(0, equals), value = words[i].substr(equals + 1);
        if (setting != "name") settings.push_back({setting, value});
        else if ((name = value).empty()) return error = "the name of a layer must not be empty", false;
    }
    List changed = list;
    if (!Add(changed, words[0], name, error)) return false;
    for (const auto &[setting, value] : settings)
        if (!Change(changed.back(), setting, value, error)) return false;
    if (!IsRight(changed.back(), error)) return false;
    list = changed;
    return true;
}

std::vector<std::pair<std::string, std::string>> Parts(const Layer &layer) {
    Layer usual{};
    usual.kind = layer.kind;
    std::vector<std::pair<std::string, std::string>> parts = {{"kind", KindName(layer.kind)}};
    if (layer.name != parts[0].second) parts.push_back({"name", layer.name});
    for (const std::string &setting : SettingsOf(layer.kind))
        if (const std::string value = Value(layer, setting); value != Value(usual, setting)) parts.push_back({setting, value});
    return parts;
}

std::string Write(const Layer &layer) {
    std::string words = KindName(layer.kind);
    for (const auto &[name, value] : Parts(layer))
        if (name != "kind") words += " " + name + "=" + (name == "name" ? "\"" + value + "\"" : value);
    return words;
}

std::string FileOf(const Layer &layer, const std::string &video) {
    const size_t dot = video.rfind('.');
    const std::string ending = IsDepth(layer.kind) && layer.exr ? "" : IsDepth(layer.kind) || IsTransparent(layer) ? ".mov" : video.substr(dot);
    return video.substr(0, dot) + " " + layer.name + ending;
}

Plan MakePlan(const List &list) {
    Plan plan;
    for (const Layer &layer : list) {
        switch (layer.kind) {
        case Kind::Clean:
            (layer.weapon ? plan.clean : plan.withoutWeapon) = true;
            if (layer.hud) (layer.weapon ? plan.usual : plan.withoutWeaponHud) = true;
            break;
        case Kind::World:
            plan.world = true;
            plan.worldHud |= layer.hud;
            break;
        case Kind::Players:
            plan.players = plan.world = true;
            (layer.weapon ? plan.clean : plan.withoutWeapon) = true;
            break;
        case Kind::Hud: plan.hud = true; break;
        case Kind::Mask: plan.players = true; break;
        case Kind::WorldDepth: plan.world = plan.worldDepth = true; break;
        case Kind::PlayersDepth: plan.players = true; [[fallthrough]];
        case Kind::Depth: (layer.weapon ? plan.depth : plan.depthWithoutWeapon) = true; break;
        }
    }
    return plan;
}

bool Plan::Has(const Plan &other) const {
    for (const auto part : {&Plan::usual, &Plan::clean, &Plan::depth, &Plan::depthWithoutWeapon, &Plan::withoutWeapon, &Plan::withoutWeaponHud,
                            &Plan::world, &Plan::worldHud, &Plan::worldDepth, &Plan::players, &Plan::hud})
        if (other.*part && !(this->*part)) return false;
    return true;
}

List Recorded(const List &list) {
    List recorded;
    std::copy_if(list.begin(), list.end(), std::back_inserter(recorded), [](const Layer &layer) { return layer.record; });
    return recorded;
}

int Drawings(const List &list) { return 1 + MakePlan(Recorded(list)).Passes(); }

} // namespace layers
