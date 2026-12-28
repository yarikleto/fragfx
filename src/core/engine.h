#pragma once
#include "killrules.h"
#include "sdk.h"
#include <cstdint>
#include <string>
#include <vector>

namespace platform {
sdk::CreateInterfaceFn FindFactory(const char *module);
}

namespace engine {
bool Exec(const std::string &command);
bool ExecNow(const std::string &command);
bool HookQuit(void (*onQuit)());
bool GetCvar(const char *name, std::string &value);
bool OverrideCvar(const char *name, double value);
bool GetCvarNumber(const char *name, double &value);

struct Demo {
    bool playing = false, inGame = false, paused = false;
    int tick = 0, totalTicks = 0;
};
Demo GetDemo();
std::string GetMap();
bool StopFrameTime(bool stop);
bool AllowSlowFrames(bool on);

struct MatchClock {
    int start = -1;
    double rate = 0;
};
MatchClock GetMatchClock();
double GetPictureTick();

using killrules::kFirstSteamId;
struct Player {
    uint64_t steamId;
    std::string name;
    int userId;
    int key;
    int place;
};
std::vector<Player> GetPlayers();
void *GetEntity(int place);
int GetWatchedUserId();
uint64_t GetWatchedPlayer();

enum SpectatorMode { kFirstPerson = 4, kChase = 5 };
int GetSpectatorMode();

bool HasInput();

using ViewCallback = bool (*)(float *position, float *angles, float *fov);
bool HookView(ViewCallback callback);

struct KillSeconds {
    double usual = 0, own = 0;
};
struct KillFeed {
    killrules::Change (*change)(const killrules::Kill &kill);
    KillSeconds (*seconds)();
    bool (*expires)();
};
bool HookKills(const KillFeed &feed);
void ShowKill(const killrules::Change &kill);
bool HookSounds(bool (*plays)(const char *file));
}
