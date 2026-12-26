#include "engine.h"
#include "../platform/class_table.h"
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {
// VEngineClient014 slots, checked in the running game.
enum EngineSlot { kGetPlayerInfo = 8, kGetPlayerForUserId = 9, kGetLocalPlayer = 12, kIsInGame = 26, kGetNetChannelInfo = 78,
                  kIsPlayingDemo = 82, kGetDemoPlaybackTick = 86, kGetDemoPlaybackTotalTicks = 89, kIsDemoPaused = 90,
                  kExecuteClientCmd = 108, kClientCmdUnrestricted = 113 };

void *Client() {
    static void *client = nullptr;
    if (!client)
        if (auto factory = platform::FindFactory("engine")) client = factory("VEngineClient014", nullptr);
    return client;
}

// 64-bit ConVar layout: ConCommandBase (0x30), IConVar vtable, parent, default value, current string.
struct ConVarView {
    char base[0x30];
    void *iconvarVtable;
    ConVarView *parent;
    const char *defaultValue;
    const char *stringValue;
    int stringLength;
    uint32_t floatValue, intValue; // both XOR-ed with the low half of the variable's address
};

// Player slots. These follow the live demo camera; the player's networked fields hold what was watched
// when the demo was recorded.
enum PlayerSlot { kGetObserverMode = 357, kGetObserverTarget = 358 };

void *Entity(int index) {
    static void *entities = nullptr;
    if (!entities)
        if (auto factory = platform::FindFactory("client")) entities = factory("VClientEntityList003", nullptr);
    return entities ? sdk::VCall<void *, int>(entities, 3 /* GetClientEntity */, index) : nullptr;
}
void *Viewer() { return Client() ? Entity(sdk::VCall<int>(Client(), kGetLocalPlayer)) : nullptr; }

// The start of the game's global variables for drawing a frame.
struct Globals {
    float realTime;
    int frameCount;
    float absoluteFrameTime, absoluteFrameTimeDeviation, currentTime, frameTime;
    int maxClients, tickCount; // tickCount is not used: during demos it is sometimes ahead by several ticks
    float intervalPerTick, interpolation; // interpolation: 0 to 1, the way from this tick to the next
};

// The client stores the pointer to them near the start of its first interface function, Connect.
const Globals *FindGlobals() {
    auto factory = platform::FindFactory("client");
    void *client = factory ? factory("VClient018", nullptr) : nullptr;
    if (!client) return nullptr;
    auto *code = reinterpret_cast<const unsigned char *>((*reinterpret_cast<void ***>(client))[0]);
    for (int i = 0; i < 0x100; i++) {
        if (code[i] != 0x48 || code[i + 1] != 0x89 || code[i + 2] != 0x1d) continue; // mov [rip + offset], rbx
        int32_t offset;
        memcpy(&offset, code + i + 3, sizeof offset);
        auto *globals = *reinterpret_cast<const Globals *const *>(code + i + 7 + offset);
        bool plausible = globals && globals->intervalPerTick > 0.001f && globals->intervalPerTick < 0.1f &&
                         globals->interpolation >= 0 && globals->interpolation <= 1;
        return plausible ? globals : nullptr;
    }
    return nullptr;
}

// VCLIENTENGINETOOLS001 slots (8 and 9 on Windows).
enum ToolsSlot { kSetupEngineView = 10, kSetupAudioState = 11 };
using SetupEngineViewFn = bool (*)(void *, float *, float *, float *);
using SetupAudioStateFn = bool (*)(void *, float *);
SetupEngineViewFn g_setupEngineView = nullptr;
SetupAudioStateFn g_setupAudioState = nullptr;
engine::ViewCallback g_viewCallback = nullptr;

bool OnSetupEngineView(void *self, float *position, float *angles, float *fov) {
    bool changed = g_setupEngineView(self, position, angles, fov);
    return g_viewCallback(position, angles, fov) || changed;
}
bool OnSetupAudioState(void *self, float *state) { // position, angles, and whether it is under water
    bool changed = g_setupAudioState(self, state);
    return g_viewCallback(state, state + 3, nullptr) || changed;
}

// Player info: version, SteamID64, name, and more that is not needed here.
struct PlayerInfo {
    uint64_t version, steamId;
    char name[128];
    int userId;
    char rest[1024];
};
// Puts another function into a table of virtual functions. False if the table is not what it should be.
template <typename F> bool Replace(void **entry, F replacement, F &original) {
    if (!platform::InSameFile(entry, *entry)) return false;
    const uintptr_t page = uintptr_t(sysconf(_SC_PAGESIZE)), first = uintptr_t(entry) & ~(page - 1);
    if (mprotect(reinterpret_cast<void *>(first), uintptr_t(entry + 1) - first, PROT_READ | PROT_WRITE)) return false;
    original = reinterpret_cast<F>(*entry);
    *entry = reinterpret_cast<void *>(replacement);
    return true;
}

// Without news from the server for half a second, the game no longer moves players smoothly: they jump and then stand
// still. It asks the real clock, also in a demo, so a recording that renders slowly would become jerky.
enum ChannelSlot { kGetTimeSinceLastReceived = 22 };
using SecondsWithoutNewsFn = float (*)(void *);
SecondsWithoutNewsFn g_secondsWithoutNews = nullptr;
std::atomic<bool> g_slowFrames{false};

float OnSecondsWithoutNews(void *channel) { return g_slowFrames ? 0 : g_secondsWithoutNews(channel); }

constexpr int kSetQuitting = 10;
using SetQuittingFn = void (*)(void *, int);
SetQuittingFn g_setQuitting = nullptr;
void (*g_onQuit)() = nullptr;

void OnSetQuitting(void *self, int how) { // 0: not at all
    if (how) g_onQuit();
    g_setQuitting(self, how);
}

// The part of the kill feed that gets events begins 32 bytes into the object.
constexpr long kKillFeedEvents = 32;
enum KillFeedSlot { kFireGameEvent = 2, kRemoveOldKills = 10 };
enum EventSlot { kGetEventName = 2, kGetEventInt = 7 };
using FireGameEventFn = void (*)(void *, void *);
using RemoveOldKillsFn = void (*)(void *);
FireGameEventFn g_fireGameEvent = nullptr;
RemoveOldKillsFn g_removeOldKills = nullptr;
engine::Kill (*g_showsKill)(int) = nullptr;
bool (*g_killsExpire)() = nullptr;

// The kill feed marks the kills of the local player, which is the camera while a demo plays. For one kill, the camera
// says that it is the killer.
constexpr int kGetPlayerIndex = 85;
using GetIndexFn = int (*)(void *);
GetIndexFn g_getPlayerIndex = nullptr;
void *g_disguised = nullptr;
int g_disguise = 0;

int OnGetPlayerIndex(void *self) { return self == g_disguised ? g_disguise : g_getPlayerIndex(self); }

void Disguise(int userId) {
    void *viewer = Viewer();
    if (!viewer || (!g_getPlayerIndex && !Replace(*reinterpret_cast<void ***>(viewer) + kGetPlayerIndex, OnGetPlayerIndex, g_getPlayerIndex)))
        return;
    g_disguise = sdk::VCall<int, int>(Client(), kGetPlayerForUserId, userId);
    g_disguised = viewer;
}

void OnKillFeedEvent(void *self, void *event) {
    const char *name = sdk::VCall<const char *>(event, kGetEventName);
    if (name && !strcmp(name, "player_death")) {
        const int killer = sdk::VCall<int, const char *, int>(event, kGetEventInt, "attacker", 0);
        const engine::Kill kill = g_showsKill(killer);
        if (kill == engine::Kill::Hidden) return;
        if (kill == engine::Kill::Marked) Disguise(killer);
    }
    g_fireGameEvent(self, event);
    g_disguised = nullptr;
}
void OnRemoveOldKills(void *self) {
    if (g_killsExpire()) g_removeOldKills(self);
}

// Every sound of the game and of the demo is asked for its name when it begins, and this one is never played.
constexpr const char *kNoSound = "common/null.wav";
constexpr int kGetFileName = 0;
using GetFileNameFn = const char *(*)(void *, char *, size_t);
GetFileNameFn g_getFileName = nullptr;
bool (*g_soundPlays)(const char *) = nullptr;

// Names are also asked for in order to load files, and then they must be right. Only the code that begins a sound
// compares the name with kNoSound right after the call.
bool BeginsSound(const unsigned char *code) {
    for (int i = 0; i < 0x90; i++) {
        if (code[i] != 0x48 || code[i + 1] != 0x8d || code[i + 2] != 0x35) continue; // lea rsi, [rip + offset]
        int32_t offset;
        memcpy(&offset, code + i + 3, sizeof offset);
        auto *text = reinterpret_cast<const char *>(code + i + 7 + offset);
        if (platform::InSameFile(text, code) && !strcmp(text, kNoSound)) return true;
    }
    return false;
}

const char *OnGetFileName(void *self, char *buffer, size_t size) {
    const char *name = g_getFileName(self, buffer, size);
    const bool plays = !name || g_soundPlays(name) || !BeginsSound(static_cast<const unsigned char *>(__builtin_return_address(0)));
    return plays ? name : kNoSound;
}

bool ReadPlayer(int slot, PlayerInfo &info) {
    info = {};
    if (!sdk::VCall<bool, int, void *>(Client(), kGetPlayerInfo, slot, &info)) return false;
    info.name[sizeof info.name - 1] = 0;
    return info.steamId != 0;
}

ConVarView *FindVar(const char *name) {
    auto getFactory = reinterpret_cast<sdk::CreateInterfaceFn (*)()>(dlsym(RTLD_DEFAULT, "VStdLib_GetICVarFactory"));
    void *cvar = getFactory ? getFactory()("VEngineCvar007", nullptr) : nullptr;
    auto *var = cvar ? sdk::VCall<ConVarView *>(cvar, sdk::kFindVar, name) : nullptr;
    return var && var->parent && var->parent->stringValue ? var->parent : nullptr;
}
} // namespace

namespace engine {

bool Exec(const std::string &command) {
    if (!Client()) return false;
    sdk::VCall<void, const char *, bool>(Client(), kClientCmdUnrestricted, command.c_str(), true);
    return true;
}

bool ExecNow(const std::string &command) {
    if (!Client()) return false;
    sdk::VCall<void, const char *>(Client(), kExecuteClientCmd, command.c_str());
    return true;
}

bool HookQuit(void (*onQuit)()) {
    void **table = platform::FindClassTable("engine", "7CEngine", 0);
    if (!table) return false;
    g_onQuit = onQuit;
    return Replace(table + kSetQuitting, OnSetQuitting, g_setQuitting);
}

bool GetCvar(const char *name, std::string &value) {
    ConVarView *var = FindVar(name);
    if (!var) return false;
    value = var->stringValue;
    return true;
}

bool OverrideCvar(const char *name, int value) {
    ConVarView *var = FindVar(name);
    if (!var) return false;
    const uint32_t key = uint32_t(reinterpret_cast<uintptr_t>(var));
    const int current = int(var->intValue ^ key);
    float asFloat;
    uint32_t bits = var->floatValue ^ key;
    memcpy(&asFloat, &bits, sizeof asFloat);
    if (asFloat != float(current)) return false; // not stored the way this code expects
    asFloat = float(value);
    memcpy(&bits, &asFloat, sizeof bits);
    var->floatValue = bits ^ key;
    var->intValue = uint32_t(value) ^ key;
    return true;
}

double GetExactTick() {
    static const Globals *globals = nullptr;
    if (!globals) globals = FindGlobals();
    double between = globals ? globals->interpolation : 0;
    return GetDemo().tick + (between >= 0 && between <= 1 ? between : 0);
}

Demo GetDemo() {
    Demo d;
    if (!Client()) return d;
    d.playing = sdk::VCall<bool>(Client(), kIsPlayingDemo);
    d.inGame = sdk::VCall<bool>(Client(), kIsInGame);
    if (d.playing) {
        d.tick = sdk::VCall<int>(Client(), kGetDemoPlaybackTick);
        d.totalTicks = sdk::VCall<int>(Client(), kGetDemoPlaybackTotalTicks);
        d.paused = sdk::VCall<bool>(Client(), kIsDemoPaused);
    }
    return d;
}

bool AllowSlowFrames(bool on) {
    g_slowFrames = on;
    if (!on || g_secondsWithoutNews) return true;
    void *channel = Client() ? sdk::VCall<void *>(Client(), kGetNetChannelInfo) : nullptr;
    if (!channel) return false;
    const float seconds = sdk::VCall<float>(channel, kGetTimeSinceLastReceived);
    if (!(seconds >= 0 && seconds < 3600)) return false;
    void **table = *reinterpret_cast<void ***>(channel);
    return Replace(table + kGetTimeSinceLastReceived, OnSecondsWithoutNews, g_secondsWithoutNews);
}

std::vector<Player> GetPlayers() {
    std::vector<Player> players;
    for (int slot = 1; slot <= 64 && Client(); slot++) {
        PlayerInfo info;
        if (ReadPlayer(slot, info)) players.push_back({info.steamId, info.name, info.userId});
    }
    return players;
}

uint64_t GetWatchedPlayer() {
    void *viewer = Viewer();
    if (!viewer || sdk::VCall<int>(viewer, kGetObserverMode) != kFirstPerson) return 0;
    void *target = sdk::VCall<void *>(viewer, kGetObserverTarget);
    PlayerInfo info;
    for (int slot = 1; target && slot <= 64; slot++)
        if (Entity(slot) == target) return ReadPlayer(slot, info) ? info.steamId : 0;
    return 0;
}

int GetSpectatorMode() {
    void *viewer = Viewer();
    return viewer ? sdk::VCall<int>(viewer, kGetObserverMode) : 0;
}

bool HasInput() {
    // The game captures the mouse exactly while its picture is in control.
    static auto captured = reinterpret_cast<int (*)()>(dlsym(RTLD_DEFAULT, "SDL_GetRelativeMouseMode"));
    return captured && captured();
}

bool HookView(ViewCallback callback) {
    if (g_viewCallback) return false;
    auto factory = platform::FindFactory("engine");
    void *tools = factory ? factory("VCLIENTENGINETOOLS001", nullptr) : nullptr;
    if (!tools) return false;
    void **table = *reinterpret_cast<void ***>(tools);
    g_viewCallback = callback;
    return Replace(table + kSetupEngineView, OnSetupEngineView, g_setupEngineView) &&
           Replace(table + kSetupAudioState, OnSetupAudioState, g_setupAudioState);
}

bool HookKills(Kill (*shows)(int), bool (*expires)()) {
    if (g_showsKill) return false;
    void **table = platform::FindClassTable("client", "20CCSGO_HudDeathNotice", kKillFeedEvents);
    if (!table) return false;
    g_showsKill = shows;
    g_killsExpire = expires;
    return Replace(table + kFireGameEvent, OnKillFeedEvent, g_fireGameEvent) &&
           Replace(table + kRemoveOldKills, OnRemoveOldKills, g_removeOldKills);
}

bool HookSounds(bool (*plays)(const char *)) {
    if (g_soundPlays) return false;
    void **table = platform::FindClassTable("engine", "9CSfxTable", 0);
    if (!table) return false;
    g_soundPlays = plays;
    return Replace(table + kGetFileName, OnGetFileName, g_getFileName);
}

} // namespace engine
