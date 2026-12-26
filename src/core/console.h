#pragma once
#include "sdk.h"
#include <string>

namespace console {
// Resolves Msg/Warning and ICvar from the game's libraries and registers our commands.
bool Init();
void Print(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// False if it is not one of our own commands.
bool Run(const std::string &line, std::string &problem);
} // namespace console
