#include "engine.h"
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {
// VEngineClient014 slots, checked in the running game.
enum EngineSlot { kGetPlayerInfo = 8, kGetLocalPlayer = 12, kIsInGame = 26, kIsPlayingDemo = 82, kGetDemoPlaybackTick = 86,
                  kGetDemoPlaybackTotalTicks = 89, kIsDemoPaused = 90, kClientCmdUnrestricted = 113 };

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
    char rest[1024];
};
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

std::vector<Player> GetPlayers() {
    std::vector<Player> players;
    for (int slot = 1; slot <= 64 && Client(); slot++) {
        PlayerInfo info;
        if (ReadPlayer(slot, info)) players.push_back({info.steamId, info.name});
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
    const uintptr_t page = uintptr_t(sysconf(_SC_PAGESIZE)), first = uintptr_t(table + kSetupEngineView) & ~(page - 1);
    if (mprotect(reinterpret_cast<void *>(first), uintptr_t(table + kSetupAudioState + 1) - first, PROT_READ | PROT_WRITE))
        return false;
    g_viewCallback = callback;
    g_setupEngineView = reinterpret_cast<SetupEngineViewFn>(table[kSetupEngineView]);
    g_setupAudioState = reinterpret_cast<SetupAudioStateFn>(table[kSetupAudioState]);
    table[kSetupEngineView] = reinterpret_cast<void *>(OnSetupEngineView);
    table[kSetupAudioState] = reinterpret_cast<void *>(OnSetupAudioState);
    return true;
}

} // namespace engine
