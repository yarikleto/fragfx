#pragma once
#include "killrules.h"
#include "sdk.h"
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace killfeed {
struct Choice {
    uint64_t player = 0;
    uint64_t mark = 0;
    bool keep = false;
    double seconds = 0, ownSeconds = 0;
    std::vector<killrules::Options> rules;
};
struct Seen {
    int id, tick;
    struct Person {
        int number;
        uint64_t steamId;
        std::string name;
    } players[killrules::kRoles];
    killrules::Kill kill;
    bool shown;
    int rule;
};

bool Set(const Choice &choice, std::string &error);
const Choice &Now();
void Block(bool on);
bool ShowFake(const killrules::Options &fake, std::string &error);

bool Watch();
const std::deque<Seen> &Last();
const char *Numbers();
std::string Command(const sdk::CCommand &args);
}
