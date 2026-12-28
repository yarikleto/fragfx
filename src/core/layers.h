// Parts of the picture that are recorded apart. fragfx-core checks job files with these rules too, so nothing here may
// need the game.
#pragma once
#include "looks.h"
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
    double near = 10, far = 3000; // in units of the game
    looks::Look look;
};
using List = std::vector<Layer>;

constexpr size_t kMost = 8;

const char *KindName(Kind kind);
std::vector<std::string> KindNames();
bool IsDepth(Kind kind);
bool IsTransparent(const Layer &layer);

std::vector<std::string> SettingsOf(Kind kind);
std::string Value(const Layer &layer, const std::string &setting);
std::vector<std::string> Choices(const std::string &setting); // empty for numbers and variables
bool IsForLooks(const std::string &setting);
bool HasRules(Kind kind);

// Everything below leaves the list alone if it fails.
// add <kind> [name], remove <name>|all, move <name> <place>, set <name> <setting> <value>,
// rule add|edit|move|remove|clear <name> ..., as in looks::Edit
bool Edit(List &list, const std::vector<std::string> &words, std::string &error);
// Adds a layer that is written like: depth name="far away" far=3000 [part=players look=hide] [look=show]
bool Read(List &list, const std::string &words, std::string &error);
// Its kind, its name if it has one of its own, and the settings that are not the usual ones. Without its rules.
std::vector<std::pair<std::string, std::string>> Parts(const Layer &layer);
std::string Write(const Layer &layer);
// Where the layer of a video is saved.
std::string FileOf(const Layer &layer, const std::string &video);
const Layer *Find(const List &list, const std::string &name);

// What has to be drawn with one look.
struct Scene {
    looks::Look look;
    bool usual = false, clean = false, depth = false, depthWithoutWeapon = false; // without a drawing of their own in the usual scene
    bool withoutWeapon = false, withoutWeaponHud = false;
    bool world = false, worldHud = false, worldDepth = false;
    bool players = false, hud = false; // over black and over white
    bool Has(const Scene &other) const;
};
// What the game has to draw besides the usual picture.
struct Plan {
    std::vector<Scene> scenes = {{}}; // the first one looks as usual
    const Scene *Find(const looks::Look &look) const;
    bool DrawsMain(const Scene &scene) const; // once more, for what the usual scene copies from the usual picture
    int Passes() const;
    bool Has(const Plan &other) const;
};
looks::Look WorldLookOf(const Layer &layer); // of the picture without players that a players layer is cut out with
Plan MakePlan(const List &list);
List Recorded(const List &list); // without those that are only for looking at
int Drawings(const List &list);  // of each picture while these layers are recorded

} // namespace layers
