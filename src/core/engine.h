// Access to the running game. The platform part supplies FindFactory(); the rest is shared.
#pragma once
#include "killrules.h"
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
bool OverrideCvar(const char *name, double value);
bool GetCvarNumber(const char *name, double &value); // that the game works with

struct Demo {
    bool playing = false, inGame = false, paused = false;
    int tick = 0, totalTicks = 0;
};
Demo GetDemo();
std::string GetMap(); // without the folder of a workshop map; empty while none is loaded
// While it is stopped, the game can draw the same frame again without anything going on. False if that is not possible.
bool StopFrameTime(bool stop);
// Keeps the movement in a demo smooth when frames take long. False if this game version does not allow it.
bool AllowSlowFrames(bool on);

struct MatchClock {
    int start = -1;  // the server's tick at the start of the demo, or -1 while it is not known
    double rate = 0; // ticks in a second
};
MatchClock GetMatchClock();
// The demo tick that the picture being drawn shows. After a jump the game is a few ticks behind the one it reports.
double GetPictureTick(); // once for every frame

using killrules::kFirstSteamId;
struct Player {
    uint64_t steamId; // 0 for bots
    std::string name;
    int userId; // what events of the game call the player
    int key;    // the number key that shows this player's view, or -1
    int place;  // in the match, from 1
};
std::vector<Player> GetPlayers(); // without GOTV
void *GetEntity(int place); // a thing in the match, or nullptr
int GetWatchedUserId();           // the player whose view is shown, or 0
uint64_t GetWatchedPlayer();      // SteamID64 of the player whose view is shown, or 0

enum SpectatorMode { kFirstPerson = 4, kChase = 5 }; // as in the command spec_mode
int GetSpectatorMode(); // 0 if unknown

// False while the console or a menu is open, or another program is in front.
bool HasInput();

// Called for every rendered frame with the game's view, and again for the place sound is heard from (then
// without fov). Returns true if it changed the values.
using ViewCallback = bool (*)(float *position, float *angles, float *fov);
bool HookView(ViewCallback callback);

// How long kills stay. 0: as the game has it.
struct KillSeconds {
    double usual = 0, own = 0; // own: kills with a mark
};
struct KillFeed {
    killrules::Change (*change)(const killrules::Kill &kill);
    KillSeconds (*seconds)();
    bool (*expires)(); // asked in every frame: may old kills disappear
};
bool HookKills(const KillFeed &feed);
void ShowKill(const killrules::Change &kill); // one that did not happen; needs HookKills
// Asked for every sound that begins, with the name of its file. Comes from several threads.
bool HookSounds(bool (*plays)(const char *file));
} // namespace engine
