#pragma once
#include <array>

namespace exposure {
using State = std::array<unsigned char, 0x3c>;
bool Find(void *renderView);
State Get();
void Set(const State &state);
}
