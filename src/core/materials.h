#pragma once
#include <string>
#include <vector>

namespace materials {

enum class Part {
    Map, Sky, Props, Ropes, Decals, Players, Weapons, Shells, Stickers, StatTrak, Models, Particles, Sprites, Overlays,
    ShellSmoke, DepthOnly, Screens, Outlines, Missing, Other,
    Figures,
    None
};
bool IsTrail(const char *name);
Part PartOf(const char *name, const char *group, const char *shader);
const std::vector<std::string> &PartNames();

enum class Class {
    World,
    Figure,
    Effect,
    Glow,
    Screen,
    Special,
};
Class ClassOf(const char *name, const char *group, const char *shader);
bool IsFigure(Part part);
bool CanSwap(const char *shader, const char *other);

}
