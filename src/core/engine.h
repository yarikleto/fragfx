// Access to the running game. The platform part supplies FindFactory(); the rest is shared.
#pragma once
#include "sdk.h"
#include <cstdint>
#include <string>
#include <vector>

namespace platform {
// Returns CreateInterface of a loaded game module ("engine", "client"), or nullptr.
sdk::CreateInterfaceFn FindFactory(const char *module);
} // namespace platform

namespace engine {
// All functions: main thread only.
bool Exec(const std::string &command);               // queues a console command
bool GetCvar(const char *name, std::string &value);  // reads a console variable
// Changes the value the game works with but not the text it saves, so the user's settings stay as they are.
bool OverrideCvar(const char *name, int value);

struct Demo {
    bool playing = false, inGame = false, paused = false;
    int tick = 0, totalTicks = 0;
};
Demo GetDemo();
double GetExactTick(); // where the picture being drawn is between two demo ticks; whole ticks if unknown

struct Player {
    uint64_t steamId;
    std::string name;
};
std::vector<Player> GetPlayers(); // people only, without bots and GOTV
uint64_t GetWatchedPlayer();      // SteamID64 of the player whose view is shown, or 0

enum SpectatorMode { kFirstPerson = 4, kChase = 5 }; // as in the command spec_mode
int GetSpectatorMode(); // 0 if unknown

// False while the console or a menu is open, or another program is in front.
bool HasInput();

// Called for every rendered frame with the game's view, and again for the place sound is heard from (then
// without fov). Returns true if it changed the values.
using ViewCallback = bool (*)(float *position, float *angles, float *fov);
bool HookView(ViewCallback callback);
} // namespace engine
