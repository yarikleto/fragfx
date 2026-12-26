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
bool ExecNow(const std::string &command);
// Called when the game begins to quit for any reason, before it saves the user's settings.
bool HookQuit(void (*onQuit)());
bool GetCvar(const char *name, std::string &value);  // reads a console variable
// Changes the value the game works with but not the text it saves, so the user's settings stay as they are.
bool OverrideCvar(const char *name, int value);

struct Demo {
    bool playing = false, inGame = false, paused = false;
    int tick = 0, totalTicks = 0;
};
Demo GetDemo();
// Keeps the movement in a demo smooth when frames take long. False if this game version does not allow it.
bool AllowSlowFrames(bool on);
double GetExactTick(); // where the picture being drawn is between two demo ticks; whole ticks if unknown

constexpr uint64_t kFirstSteamId = 76561197960265728ull; // SteamID64 of account 0
struct Player {
    uint64_t steamId;
    std::string name;
    int userId; // what events of the game call the player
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

// Asked for every kill how the kill feed shows it, and in every frame whether old kills may disappear.
enum class Kill { Hidden, Shown, Marked }; // marked with a red frame, like the kills of the person who plays
bool HookKills(Kill (*shows)(int killerUserId), bool (*expires)());
// Asked for every sound that begins, with the name of its file.
bool HookSounds(bool (*plays)(const char *file));
} // namespace engine
