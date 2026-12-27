// Tells from a material of the game what is drawn with it.
#pragma once

namespace materials {

enum class Class {
    World,
    Figure,  // players, their weapons and shells
    Effect,  // smoke, fire, sparks, muzzle flashes
    Glow,    // the outlines around players that spectators see through walls
    Screen,  // what lies over the whole picture: corrections of color, HUD
    Special, // shadows and questions of the game about what is visible
};
Class ClassOf(const char *name, const char *group, const char *shader);

} // namespace materials
