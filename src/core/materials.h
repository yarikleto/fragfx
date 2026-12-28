// Tells from a material of the game what is drawn with it.
#pragma once
#include <string>
#include <vector>

namespace materials {

// What users choose in rules for layers. None: steps and tests of the game that nobody sees, never touched by rules.
enum class Part {
    Map, Sky, Props, Ropes, Decals, Players, Weapons, Shells, Stickers, StatTrak, Models, Particles, Sprites, Overlays,
    ShellSmoke, DepthOnly, Screens, Outlines, Missing, Other,
    Figures, // all of the class Figure, and outlines; no material has it as its part
    None
};
bool IsTrail(const char *name);
Part PartOf(const char *name, const char *group, const char *shader);
const std::vector<std::string> &PartNames(); // without None

enum class Class {
    World,
    Figure,  // players, their weapons and shells
    Effect,  // smoke, fire, sparks, muzzle flashes
    Glow,    // the outlines around players that spectators see through walls
    Screen,  // what lies over the whole picture: corrections of color, HUD
    Special, // shadows and questions of the game about what is visible
};
Class ClassOf(const char *name, const char *group, const char *shader);
bool IsFigure(Part part); // always of the class Figure
bool CanSwap(const char *shader, const char *other); // ropes and sprites are described to their shaders in another way

} // namespace materials
