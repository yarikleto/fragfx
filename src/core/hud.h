// How much of the game's interface is visible.
#pragma once
#include "sdk.h"
#include <string>

namespace hud {
// Main thread only. "full", "crosshair" (with the kill feed), "killfeed" or "none"; nothing the game saves is changed.
bool Set(const std::string &choice, std::string &error);
const std::string &Choice();
std::string Command(const sdk::CCommand &args); // afx_hud
} // namespace hud
