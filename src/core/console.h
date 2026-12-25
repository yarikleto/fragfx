#pragma once
#include "sdk.h"

namespace console {
// Resolves Msg/Warning and ICvar from the game's libraries and registers our commands.
bool Init();
void Print(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
} // namespace console
