// Parts of the picture that are recorded apart. fragfx-core checks job files with these rules too, so nothing here may
// need the game.
#pragma once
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
};
using List = std::vector<Layer>;

constexpr size_t kMost = 8;

const char *KindName(Kind kind);
std::vector<std::string> KindNames();
bool IsDepth(Kind kind);
bool IsTransparent(const Layer &layer);

std::vector<std::string> SettingsOf(Kind kind);
std::string Value(const Layer &layer, const std::string &setting);
std::vector<std::string> Choices(const std::string &setting); // empty for numbers

// Everything below leaves the list alone if it fails.
// add <kind> [name], remove <name>|all, move <name> <place>, set <name> <setting> <value>
bool Edit(List &list, const std::vector<std::string> &words, std::string &error);
// Adds a layer that is written like: depth name="far away" far=3000
bool Read(List &list, const std::string &words, std::string &error);
// Its kind, its name if it has one of its own, and the settings that are not the usual ones.
std::vector<std::pair<std::string, std::string>> Parts(const Layer &layer);
std::string Write(const Layer &layer);
// Where the layer of a video is saved.
std::string FileOf(const Layer &layer, const std::string &video);
const Layer *Find(const List &list, const std::string &name);

// What the game has to draw besides the usual picture.
struct Plan {
    bool usual = false, clean = false, depth = false, depthWithoutWeapon = false; // copied from the usual picture
    bool withoutWeapon = false, withoutWeaponHud = false;
    bool world = false, worldHud = false, worldDepth = false;
    bool players = false, hud = false; // over black and over white
    int Passes() const { return withoutWeapon + world + 2 * players + 2 * hud; }
    bool Has(const Plan &other) const;
};
Plan MakePlan(const List &list);
List Recorded(const List &list); // without those that are only for looking at
int Drawings(const List &list);  // of each picture while these layers are recorded

} // namespace layers
