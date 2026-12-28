// Draws every frame of the game several times, each time with other parts, and copies the results.
#pragma once
#include "cutout.h"
#include "layers.h"
#include "materials.h"
#include <string>
#include <vector>

namespace passes {

struct Pictures {
    cutout::Bgra usual, clean, withoutWeapon, withoutWeaponHud, world, worldHud;
    std::vector<float> depth, depthWithoutWeapon, worldDepth;
    cutout::Figures figures;
    cutout::Both hud;
};
struct Frame {
    unsigned long long number = 0;
    layers::Plan plan; // the pictures below that belong to this frame
    int width = 0, height = 0;
    double nearest = 0, farthest = 0; // that the game draws
    std::vector<Pictures> scenes;     // as in the plan
    const Pictures &Of(const looks::Look &look) const { return scenes[size_t(plan.Find(look) - plan.scenes.data())]; }
};

// Something that is drawn at one place of the picture.
struct Hit {
    materials::Part part;
    std::string material, group, shader, model;
    int player = 0; // the place in the match; 0: nobody
};
struct Question {
    looks::Look look;
    bool world = false;     // without players
    double across, down;    // the place, in percent
    void (*answer)(const std::vector<Hit> &hits); // from front to back
};

// Main thread only.
bool Hook(); // nothing of the game is replaced before. False if this game version does not allow it.
// What to draw from the next frame on.
void Want(const layers::Plan &plan);
bool AllowRules(const looks::Rules &rules, std::string &error);
bool HasMaterial(const std::string &name); // of the game or of the map that is loaded
// Answered with the next frame that is drawn while something is wanted, or never after Stop.
bool Ask(const Question &question);
void Stop();
// The frame drawn last, or nullptr if it does not have all these pictures: what is wanted can have changed since.
// Valid until the next one.
const Frame *Latest(const layers::Plan &needed);
// Asked after each frame for a picture that the window shows instead. nullptr: the usual one.
void ShowInstead(const cutout::Bgra *(*picture)());

} // namespace passes
