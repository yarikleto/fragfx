#include "layers.h"
#include "text.h"
#include <algorithm>
#include <cstring>
#include <iterator>

namespace layers {
namespace {

const std::vector<std::string> kLookSettings = {"bloom", "blur", "sharp-from", "sharp-to", "blurred-until", "blurred-from", "blur-size", "smoke-veil", "hidden-parts", "variables", "effects"};
std::vector<std::string> AndLooks(std::vector<std::string> settings) {
    settings.insert(settings.end(), kLookSettings.begin(), kLookSettings.end());
    return settings;
}
const struct {
    const char *name;
    std::vector<std::string> settings;
} kKinds[] = {
    {"clean", AndLooks({"record", "format", "hud", "weapon"})},
    {"world", AndLooks({"record", "format", "hud"})},
    {"players", {"record", "format", "weapon", "background", "alpha"}},
    {"hud", {"record", "format", "background", "alpha"}},
    {"mask", {"record", "format", "weapon"}},
    {"depth", {"record", "format", "weapon", "near", "far", "curve", "as"}},
    {"world-depth", {"record", "format", "near", "far", "curve", "as"}},
    {"players-depth", {"record", "format", "weapon", "near", "far", "curve", "as"}},
};
const std::vector<std::string> kBackgrounds = {"clear", "black", "white", "green"}, kCurves = {"linear", "log", "inverse"},
                               kAlphas = {"straight", "premultiplied"}, kForms = {"video", "exr"}, kOnOff = {"off", "on"};
const std::string kOff = "off", kDefault = "default";
constexpr double kFarthest = 100000;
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

struct Range {
    double *value;
    double least, most;
};
Range NumberOf(Layer &layer, const std::string &setting) {
    looks::Look &look = layer.look;
    if (setting == "near") return {&layer.near, 1, kFarthest};
    if (setting == "far") return {&layer.far, 1, kFarthest};
    if (setting == "sharp-from") return {&look.sharpFrom, 0, kFarthest};
    if (setting == "sharp-to") return {&look.sharpTo, 0, kFarthest};
    if (setting == "blurred-until") return {&look.blurredUntil, 0, kFarthest};
    if (setting == "blurred-from") return {&look.blurredFrom, 0, kFarthest};
    if (setting == "blur-size") return {&look.blurSize, 0, 10};
    if (setting == "smoke-veil") return {&look.smokeVeil, 0, 1};
    return {};
}

bool *Switch(Layer &layer, const std::string &setting) {
    if (setting == "record") return &layer.record;
    if (setting == "hud") return &layer.hud;
    if (setting == "weapon") return &layer.weapon;
    if (setting == "alpha") return &layer.premultiplied;
    if (setting == "bloom") return &layer.look.bloom;
    if (setting == "blur") return &layer.look.blur;
    if (setting == "hidden-parts") return &layer.look.hiddenParts;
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
    else if (setting == "format") {
        if (value != kDefault) return formats::ReadNames(value, layer.formats, error);
        layer.formats.clear();
    } else if (setting == "effects") {
        if (value != kOff && !presets::IsPath(value)) return error = "effects must be the path of a preset, or off", false;
        layer.effects = {value == kOff ? "" : value, {}, {}};
    } else if (setting == "variables") return looks::ReadVariables(value, layer.look.variables, error);
    else {
        const Range range = NumberOf(layer, setting);
        double number;
        if (!text::ReadNumber(value, number) || number < range.least || number > range.most)
            return error = setting + " must be a number from " + looks::WriteNumber(range.least) + " to " + std::to_string(int(range.most)), false;
        *range.value = number;
    }
    return true;
}

bool IsRight(const Layer &layer, std::string &error) {
    auto number = looks::WriteNumber;
    if (IsDepth(layer.kind) && layer.exr && !layer.formats.empty())
        return error = "a layer with as=exr has pictures with numbers and no other format. Use as=video, or format=default", false;
    if (layer.near >= layer.far)
        return error = "near must be smaller than far, but near is " + number(layer.near) + " and far is " + number(layer.far), false;
    const looks::Look &look = layer.look;
    if (look.blurredUntil <= look.sharpFrom && look.sharpFrom <= look.sharpTo && look.sharpTo <= look.blurredFrom) return true;
    return error = "the distances of the blur must grow in this order: blurred-until " + number(look.blurredUntil) + ", sharp-from " + number(look.sharpFrom) +
                   ", sharp-to " + number(look.sharpTo) + ", blurred-from " + number(look.blurredFrom), false;
}

looks::Allowed AllowedIn(Kind kind) {
    if (kind == Kind::Hud) return looks::Allowed::None;
    return kind == Kind::Mask || IsDepth(kind) ? looks::Allowed::Shown : looks::Allowed::All;
}

bool Same(const std::string &a, const std::string &b) {
    return a.find('*') == std::string::npos && text::Fits(a, b);
}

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

}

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

bool IsForLooks(const std::string &setting) { return IndexOf(kLookSettings, setting) >= 0; }
bool HasRules(Kind kind) { return AllowedIn(kind) != looks::Allowed::None; }
bool HasEffects(Kind kind) { return kind == Kind::Clean || kind == Kind::World; }
std::vector<std::string> SettingsOf(Kind kind) { return kKinds[int(kind)].settings; }

std::vector<std::string> Choices(const std::string &setting) {
    if (setting == "background") return kBackgrounds;
    if (setting == "curve") return kCurves;
    if (setting == "alpha") return kAlphas;
    if (setting == "as") return kForms;
    Layer any{};
    return Switch(any, setting) ? kOnOff : std::vector<std::string>{};
}

std::string Value(const Layer &layer, const std::string &setting) {
    if (const Range range = NumberOf(const_cast<Layer &>(layer), setting); range.value) return looks::WriteNumber(*range.value);
    if (setting == "variables") return looks::Write(layer.look.variables);
    if (setting == "effects") return layer.effects.IsOff() ? kOff : layer.effects.preset;
    if (setting == "format") return layer.formats.empty() ? kDefault : formats::WriteNames(layer.formats);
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
    if (verb == "rule") {
        if (words.size() < 3) return error = "", false;
        const int place = Place(list, words[2], error);
        std::vector<std::string> change = words;
        change.erase(change.begin() + 2), change.erase(change.begin());
        return place >= 0 && looks::Edit(list[size_t(place)].look.rules, change, AllowedIn(list[size_t(place)].kind), error);
    }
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
    std::string settingsOnly;
    std::vector<std::string> rules;
    bool inRule = false, quoted = false;
    for (const char c : line) {
        quoted ^= c == '"';
        if (!quoted && c == '[' && !inRule) inRule = true, rules.emplace_back();
        else if (!quoted && c == ']' && inRule) inRule = false;
        else (inRule ? rules.back() : settingsOnly) += c;
    }
    if (inRule) return error = "a rule must end with ]", false;
    const std::vector<std::string> words = text::Words(settingsOnly);
    if (words.empty()) return error = "a layer needs a kind: " + Join(KindNames()), false;
    std::string name;
    std::vector<std::pair<std::string, std::string>> settings;
    std::vector<std::string> folders;
    std::vector<presets::Change> changes;
    for (size_t i = 1; i < words.size(); i++) {
        const size_t equals = words[i].find('=');
        if (equals == std::string::npos) return error = "'" + words[i] + "' needs a value, like " + words[i] + "=...", false;
        const std::string setting = words[i].substr(0, equals), value = words[i].substr(equals + 1);
        presets::Change change;
        if (setting == "folder" && !presets::IsPath(value)) return error = "'" + value + "' cannot be a folder with effects", false;
        if (setting == "folder") folders.push_back(value);
        else if (setting == "change" && !presets::ReadChange(value, change)) return error = "'" + value + "' is not a change of an effect", false;
        else if (setting == "change") changes.push_back(change);
        else if (setting != "name") settings.push_back({setting, value});
        else if ((name = value).empty()) return error = "the name of a layer must not be empty", false;
    }
    List changed = list;
    if (!Add(changed, words[0], name, error)) return false;
    Layer &added = changed.back();
    for (const auto &[setting, value] : settings)
        if (!Change(added, setting, value, error)) return false;
    if (!IsRight(added, error)) return false;
    if (added.effects.IsOff() && (!folders.empty() || !changes.empty())) return error = "changes of effects need a preset: effects=<preset>", false;
    if (folders.size() > presets::kMostFolders || changes.size() > presets::kMostChanges) return error = "there are too many folders or changes of effects", false;
    added.effects.folders = folders, added.effects.changes = changes;
    for (const std::string &rule : rules) {
        std::vector<std::string> change = text::Words(rule);
        change.insert(change.begin(), "add");
        if (looks::Edit(added.look.rules, change, AllowedIn(added.kind), error)) continue;
        return error = "rule " + std::to_string(added.look.rules.size() + 1) + ": " + (error.empty() ? "it is empty" : error), false;
    }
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
        if (name != "kind") words += " " + name + "=" + (name == "name" || name == "effects" ? "\"" + value + "\"" : value);
    for (const std::string &folder : layer.effects.folders) words += " folder=\"" + folder + "\"";
    for (const presets::Change &change : layer.effects.changes) words += " change=\"" + presets::Write(change) + "\"";
    for (const looks::Rule &rule : layer.look.rules) words += " [" + looks::Write(rule) + "]";
    return words;
}

looks::Look WorldLookOf(const Layer &layer) { return looks::KeepsWorld(layer.look) ? looks::Look{} : layer.look; }

Base BaseOf(const Layer &layer) { return layer.kind == Kind::World ? Base::World : layer.weapon ? Base::Clean : Base::WithoutWeapon; }

Plan MakePlan(const List &list, bool isBlurred) {
    Plan plan;
    plan.isBlurred = isBlurred;
    auto of = [&](const looks::Look &look, const presets::Choice &effects = {}) -> Scene & {
        if (!plan.Find(look, effects)) {
            plan.scenes.emplace_back();
            plan.scenes.back().look = look, plan.scenes.back().effects = effects;
        }
        return const_cast<Scene &>(*plan.Find(look, effects));
    };
    for (const Layer &layer : list) {
        if (layer.kind == Kind::Players) of(WorldLookOf(layer)).world = true;
        const bool putsHudOver = plan.PutsHudOver(layer), drawsHud = layer.hud && !putsHudOver;
        Scene &scene = drawsHud ? of(layer.look, layer.effects) : of(layer.look);
        scene.hud |= putsHudOver;
        switch (layer.kind) {
        case Kind::Clean:
            (layer.weapon ? scene.clean : scene.withoutWeapon) = true;
            if (drawsHud) (layer.weapon ? scene.usual : scene.withoutWeaponHud) = true;
            break;
        case Kind::World:
            scene.world = true;
            scene.worldHud |= drawsHud;
            break;
        case Kind::Players:
            scene.players = true;
            (layer.weapon ? scene.clean : scene.withoutWeapon) = true;
            break;
        case Kind::Hud: scene.hud = true; break;
        case Kind::Mask: scene.players = true; break;
        case Kind::WorldDepth: scene.world = scene.worldDepth = true; break;
        case Kind::PlayersDepth: scene.players = scene.playersInMiddle = true; [[fallthrough]];
        case Kind::Depth: (layer.weapon ? scene.depth : scene.depthWithoutWeapon) = true; break;
        }
        if (drawsHud || layer.effects.IsOff()) continue;
        const Made made{BaseOf(layer), layer.effects};
        if (std::find(scene.made.begin(), scene.made.end(), made) == scene.made.end()) scene.made.push_back(made);
    }
    return plan;
}

const Scene *Plan::Find(const looks::Look &look, const presets::Choice &effects) const {
    const auto at = std::find_if(scenes.begin(), scenes.end(), [&](const Scene &scene) { return scene.effects == effects && looks::Same(scene.look, look); });
    return at == scenes.end() ? nullptr : &*at;
}
const Scene *Plan::Of(const Layer &layer) const { return layer.hud && !PutsHudOver(layer) ? Find(layer.look, layer.effects) : Find(layer.look); }

bool Plan::DrawsMain(const Scene &scene) const {
    return &scene != scenes.data() && (scene.usual || scene.clean || ((scene.depth || scene.depthWithoutWeapon) && !scene.players));
}

int Plan::Passes() const {
    int passes = 0;
    for (const Scene &scene : scenes) passes += DrawsMain(scene) + scene.withoutWeapon + scene.world + 2 * scene.players + 2 * scene.hud;
    return passes;
}

bool Scene::Has(const Scene &other) const {
    for (const auto part : {&Scene::usual, &Scene::clean, &Scene::depth, &Scene::depthWithoutWeapon, &Scene::withoutWeapon, &Scene::withoutWeaponHud,
                            &Scene::world, &Scene::worldHud, &Scene::worldDepth, &Scene::players, &Scene::playersInMiddle, &Scene::hud})
        if (other.*part && !(this->*part)) return false;
    return std::all_of(other.made.begin(), other.made.end(), [&](const Made &one) { return std::find(made.begin(), made.end(), one) != made.end(); });
}
bool Scene::Has(Base base) const { return base == Base::Clean ? usual || clean : base == Base::World ? world : withoutWeapon; }

bool Plan::Has(const Plan &other) const {
    return isBlurred == other.isBlurred && std::all_of(other.scenes.begin(), other.scenes.end(), [&](const Scene &scene) {
        const Scene *mine = Find(scene.look, scene.effects);
        return mine && mine->Has(scene);
    });
}

List Recorded(const List &list) {
    List recorded;
    std::copy_if(list.begin(), list.end(), std::back_inserter(recorded), [](const Layer &layer) { return layer.record; });
    return recorded;
}

int Drawings(const List &list, bool isBlurred) { return 1 + MakePlan(Recorded(list), isBlurred).Passes(); }

}
