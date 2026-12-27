// Draws every frame of the game several times, each time with other parts, and copies the results.
#pragma once
#include "cutout.h"
#include "layers.h"

namespace passes {

struct Frame {
    unsigned long long number = 0;
    layers::Plan plan; // the pictures below that belong to this frame
    int width = 0, height = 0;
    double nearest = 0, farthest = 0; // that the game draws
    cutout::Bgra usual, clean, withoutWeapon, withoutWeaponHud, world, worldHud;
    std::vector<float> depth, depthWithoutWeapon, worldDepth;
    cutout::Figures figures;
    cutout::Both hud;
};

// Main thread only.
bool Hook(); // nothing of the game is replaced before. False if this game version does not allow it.
// What to draw from the next frame on.
void Want(const layers::Plan &plan);
void Stop();
// The frame drawn last, or nullptr if it does not have all these pictures: what is wanted can have changed since.
// Valid until the next one.
const Frame *Latest(const layers::Plan &needed);
// Asked after each frame for a picture that the window shows instead. nullptr: the usual one.
void ShowInstead(const cutout::Bgra *(*picture)());

} // namespace passes
