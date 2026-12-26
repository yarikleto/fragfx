// Whose kills are shown, and for how long.
#pragma once
#include "sdk.h"
#include <cstdint>
#include <string>

namespace killfeed {
struct Choice {
    uint64_t player = 0; // SteamID64; 0 for everybody
    bool keep = false;
};
// Main thread only.
bool Set(const Choice &choice, std::string &error);
const Choice &Now();
void Block(bool on); // no new kills at all, whatever is chosen
std::string Command(const sdk::CCommand &args); // afx_killfeed
} // namespace killfeed
