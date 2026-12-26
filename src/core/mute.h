// Kinds of sounds that are not heard.
#pragma once
#include "sdk.h"
#include <string>
#include <vector>

namespace mute {
// Main thread only. The kinds are "radio", "announcer", "music" and "voice".
bool Set(const std::vector<std::string> &kinds, std::string &error);
const std::vector<std::string> &Now();
std::string Command(const sdk::CCommand &args); // afx_mute
} // namespace mute
