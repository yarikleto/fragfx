// Sounds that are not heard.
#pragma once
#include "sdk.h"
#include <string>
#include <vector>

namespace mute {
struct Choice {
    std::vector<std::string> kinds; // "radio", "announcer", "music" and "voice"
    std::vector<std::string> names; // parts of the names of files, with * for any text
};
struct Sound {
    std::string name;
    bool muted;
};

// Main thread only.
bool Set(const Choice &choice, std::string &error);
const Choice &Now();

void Listen(bool on); // whether Heard() is kept up to date
const std::vector<Sound> &Heard(); // each name once, the newest first
void OnTick();
std::string Command(const sdk::CCommand &args); // afx_mute
} // namespace mute
