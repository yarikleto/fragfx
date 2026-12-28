#pragma once
#include "sdk.h"
#include <string>
#include <vector>

namespace mute {
struct Choice {
    std::vector<std::string> kinds;
    std::vector<std::string> names;
};
struct Sound {
    std::string name;
    bool muted;
};

bool Set(const Choice &choice, std::string &error);
const Choice &Now();

void Listen(bool on);
const std::vector<Sound> &Heard();
void OnTick();
std::string Command(const sdk::CCommand &args);
}
