#pragma once
#include "looks.h"
#include "presets.h"
#include <string>
#include <utility>
#include <vector>

namespace layers {

enum class Kind { Clean, World, Players, Hud, Mask, Depth, WorldDepth, PlayersDepth };
enum class Background { Clear, Black, White, Green };
enum class Curve { Linear, Log, Inverse };

struct Layer {
    Kind kind;
    std::string name;
    bool record = true, hud = false, weapon = true, premultiplied = false, exr = false;
    Background background = Background::Clear;
    Curve curve = Curve::Linear;
    double near = 10, far = 3000;
    looks::Look look;
    presets::Choice effects;
};
using List = std::vector<Layer>;

constexpr size_t kMost = 8;

const char *KindName(Kind kind);
std::vector<std::string> KindNames();
bool IsDepth(Kind kind);
bool IsTransparent(const Layer &layer);

std::vector<std::string> SettingsOf(Kind kind);
std::string Value(const Layer &layer, const std::string &setting);
std::vector<std::string> Choices(const std::string &setting);
bool IsForLooks(const std::string &setting);
bool HasRules(Kind kind);
bool HasEffects(Kind kind);

bool Edit(List &list, const std::vector<std::string> &words, std::string &error);
bool Read(List &list, const std::string &words, std::string &error);
std::vector<std::pair<std::string, std::string>> Parts(const Layer &layer);
std::string Write(const Layer &layer);
std::string FileOf(const Layer &layer, const std::string &video);
const Layer *Find(const List &list, const std::string &name);

enum class Base { Clean, WithoutWeapon, World };
Base BaseOf(const Layer &layer);
struct Made {
    Base base;
    presets::Choice effects;
    bool operator==(const Made &other) const { return base == other.base && effects == other.effects; }
};
struct Scene {
    looks::Look look;
    presets::Choice effects;
    bool usual = false, clean = false, depth = false, depthWithoutWeapon = false;
    bool withoutWeapon = false, withoutWeaponHud = false;
    bool world = false, worldHud = false, worldDepth = false;
    bool players = false, hud = false;
    std::vector<Made> made;
    bool Has(const Scene &other) const;
    bool Has(Base base) const;
};
struct Plan {
    std::vector<Scene> scenes = {{}};
    const Scene *Find(const looks::Look &look, const presets::Choice &effects = {}) const;
    const Scene *Of(const Layer &layer) const;
    bool DrawsMain(const Scene &scene) const;
    int Passes() const;
    bool Has(const Plan &other) const;
};
looks::Look WorldLookOf(const Layer &layer);
Plan MakePlan(const List &list);
List Recorded(const List &list);
int Drawings(const List &list);

}
