// Which kills are shown, how they look, and for how long.
#pragma once
#include "killrules.h"
#include "sdk.h"
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace killfeed {
struct Choice {
    uint64_t player = 0; // SteamID64 of the only one whose kills are shown; 0 for everybody
    uint64_t mark = 0;   // SteamID64 of the one whose kills are marked, or 0
    bool keep = false;
    double seconds = 0, ownSeconds = 0; // ownSeconds: of marked kills. 0: as the game has it
    std::vector<killrules::Options> rules;
};
struct Seen {
    int id, tick;
    struct Person {
        int number; // in the match, 0 for nobody
        uint64_t steamId;
        std::string name;
    } players[killrules::kRoles];
    killrules::Kill kill;
    bool shown;
    int rule; // the one that fitted, or 0
};

// Main thread only.
bool Set(const Choice &choice, std::string &error);
const Choice &Now();
void Block(bool on); // no new kills at all, whatever is chosen
bool ShowFake(const killrules::Options &fake, std::string &error);

bool Watch(); // from now on, Last() has the kills. False if this game version does not allow it.
const std::deque<Seen> &Last(); // by tick
const char *Numbers();          // on, only or off
std::string Command(const sdk::CCommand &args); // afx_killfeed
} // namespace killfeed
