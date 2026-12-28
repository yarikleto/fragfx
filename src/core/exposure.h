// How far the game has got used to the light. It measures this in what it draws, so our own passes would change it.
#pragma once
#include <array>

namespace exposure {
using State = std::array<unsigned char, 0x3c>;
bool Find(void *renderView); // the game's function that draws a view, before it is replaced
State Get();
void Set(const State &state);
} // namespace exposure
