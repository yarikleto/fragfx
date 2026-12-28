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
    layers::Plan plan;
    int width = 0, height = 0;
    double nearest = 0, farthest = 0;
    std::vector<Pictures> scenes;
    const Pictures &Of(const looks::Look &look) const { return scenes[size_t(plan.Find(look) - plan.scenes.data())]; }
};

struct Hit {
    materials::Part part;
    std::string material, group, shader, model;
    int player = 0;
};
struct Question {
    looks::Look look;
    bool world = false;
    double across, down;
    void (*answer)(const std::vector<Hit> &hits);
};

bool Hook();
void Want(const layers::Plan &plan);
bool AllowRules(const looks::Rules &rules, std::string &error);
bool HasMaterial(const std::string &name);
bool Ask(const Question &question);
void Stop();
const Frame *Latest(const layers::Plan &needed);
void ShowInstead(const cutout::Bgra *(*picture)());

}
