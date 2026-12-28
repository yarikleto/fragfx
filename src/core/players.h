#pragma once
#include "engine.h"

namespace players {
const engine::Player *Find(const std::vector<engine::Player> &players, const killrules::Who &who);
}
