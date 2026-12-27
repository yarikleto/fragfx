// Works out transparency, colors and distances from pictures. Nothing here needs the game.
#pragma once
#include "layers.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace cutout {

using Bgra = std::vector<uint8_t>;        // four values for each pixel, as the game draws them
using Straight = std::vector<uint16_t>;   // red, green, blue and transparency; the colors are not darkened by it
using Shades = std::vector<uint16_t>;     // one value for each pixel
using Distances = std::vector<float>;     // from the camera, in units of the game

// The same drawn over black and over white.
struct Both {
    Bgra black, white;
};
// Drawn one after the other, each alone: the players, what is in front of them like smoke, and the held weapon.
struct Figures {
    Both players, effects, weapon;
};

// How much of a player or weapon is seen, from 0 to 65535.
Shades Coverage(const Figures &figures, bool weapon);
// The players that give `clean` when they are placed over `world`.
Straight CutPlayers(const Shades &coverage, const Bgra &clean, const Bgra &world);
Straight CutHud(const Both &hud);
void Premultiply(Straight &picture);
Bgra PutOver(const Straight &picture, layers::Background background);

// `depth` is what the game stores, from 0 at the nearest to 1 at the farthest distance that it draws.
Distances ToDistances(std::vector<float> depth, double nearest, double farthest);
// Everything that is no player gets the farthest distance.
void KeepPlayers(Distances &distances, const Figures &figures, bool weapon, double farthest);
Shades ToShades(const Distances &distances, const layers::Layer &layer);
// 10-bit video keeps black as 64 and white as 940.
void ToVideoLevels(Shades &shades);

} // namespace cutout
