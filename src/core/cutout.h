#pragma once
#include "layers.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace cutout {

using Bgra = std::vector<uint8_t>;
using Straight = std::vector<uint16_t>;
using Shades = std::vector<uint16_t>;
using Distances = std::vector<float>;

struct Both {
    Bgra black, white;
};
struct Figures {
    Both players, effects, weapon;
};

Shades Coverage(const Figures &figures, bool weapon);
Straight CutPlayers(const Shades &coverage, const Bgra &clean, const Bgra &world);
Straight CutHud(const Both &hud);
void Premultiply(Straight &picture);
Bgra PutOver(const Straight &picture, layers::Background background);
void PutOver(const Straight &picture, Bgra &behind);

Distances ToDistances(std::vector<float> depth, double nearest, double farthest);
void KeepPlayers(Distances &distances, const Figures &figures, bool weapon, double farthest);
Shades ToShades(const Distances &distances, const layers::Layer &layer);
void ToVideoLevels(Shades &shades);

}
