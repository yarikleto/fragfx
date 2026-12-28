// Finds the player that the user means.
#pragma once
#include "engine.h"

namespace players {
const engine::Player *Find(const std::vector<engine::Player> &players, const killrules::Who &who); // nullptr: not in the match
} // namespace players
