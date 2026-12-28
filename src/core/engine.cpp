#include "engine.h"
#include "../platform/class_table.h"
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <map>
#include <utility>

namespace {
// VEngineClient014 slots, checked in the running game.
enum EngineSlot { kGetPlayerInfo = 8, kGetPlayerForUserId = 9, kGetLocalPlayer = 12, kGetLastTimeStamp = 14, kIsInGame = 26, kGetLevelNameShort = 53, kGetNetChannelInfo = 78,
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
    char guid[33];
    uint32_t friendsId;
    char friendsName[128];
    bool isBot, isGotv;
    char rest[1024];
};
using platform::Replace;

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

// The list of players that the game shows names from. It is found by its class among the things in the match.
enum ResourceSlot { kGetPlayerName = 253, kGetTeam = 260 };
void **ResourceTable() {
    static void **table = platform::FindClassTable("client", "19C_CS_PlayerResource", 0);
    return table;
}
void *Resource() {
    static int last = 0;
    auto is = [](int index) {
        void *entity = Entity(index);
        return entity && *reinterpret_cast<void ***>(entity) == ResourceTable() ? entity : nullptr;
    };
    if (!ResourceTable()) return nullptr;
    if (void *resource = last ? is(last) : nullptr) return resource;
    for (last = 65; last < 2048; last++)
        if (void *resource = is(last)) return resource;
    last = 0;
    return nullptr;
}

// The spectator panel keeps whether the teams are on the other sides of the screen. The function that tells it is
// called right before the panel stores the answer, a little in front of one of the panel's own functions.
bool SidesAreSwapped() {
    using SwappedFn = bool (*)();
    static SwappedFn swapped = []() -> SwappedFn {
        constexpr int kUpdatePanel = 81, kFurthest = 0x8000;
        const unsigned char store[] = {0x41, 0x88, 0x87, 0xc3, 0x0d, 0, 0}; // mov [r15 + 0xdc3], al
        void **table = platform::FindClassTable("client", "18CCSGO_HudSpectator", 0);
        auto *code = table ? static_cast<const unsigned char *>(table[kUpdatePanel]) : nullptr;
        if (!code || !platform::InSameFile(table, code) || !platform::InSameFile(table, code - kFurthest)) return nullptr;
        for (int back = 0; back < kFurthest; back++) {
            const unsigned char *at = code - back;
            if (memcmp(at, store, sizeof store) || at[-5] != 0xe8) continue; // call
            int32_t offset;
            memcpy(&offset, at - 4, sizeof offset);
            auto *function = const_cast<unsigned char *>(at + offset);
            return platform::InSameFile(table, function) ? reinterpret_cast<SwappedFn>(function) : nullptr;
        }
        return nullptr;
    }();
    return swapped && swapped();
}

constexpr int kMostPlayers = 64;

// The keys 1 to 5 show the players on the left of the screen, and 6 to 0 those on the right.
std::vector<int> SpectatorKeys() {
    enum Team { kTerrorists = 2, kCounterTerrorists = 3 };
    std::vector<int> keys(kMostPlayers + 1, -1);
    void *resource = Resource();
    if (!resource) return keys;
    const bool swapped = SidesAreSwapped();
    int left = 0, right = 0;
    for (int slot = 1; slot <= kMostPlayers; slot++) {
        if (!Entity(slot)) continue;
        const int team = sdk::VCall<int, int>(resource, kGetTeam, slot);
        if (team != kTerrorists && team != kCounterTerrorists) continue;
        const bool isLeft = (team == kCounterTerrorists) != swapped;
        int &before = isLeft ? left : right;
        if (before < 5) keys[slot] = (++before + (isLeft ? 0 : 5)) % 10;
    }
    return keys;
}

// The part of the kill feed that gets events begins 32 bytes into the object.
constexpr long kKillFeedEvents = 32;
enum KillFeedSlot { kFireGameEvent = 2, kRemoveOldKills = 10 };
enum EventSlot { kGetEventName = 2, kIsReliable, kIsLocal, kIsEmpty, kGetBool, kGetEventInt, kGetUint64, kGetFloat,
                 kGetEventString, kGetWideString, kGetPointer, kForEach = 20 };
using FireGameEventFn = void (*)(void *, void *);
using RemoveOldKillsFn = void (*)(void *);
FireGameEventFn g_fireGameEvent = nullptr;
RemoveOldKillsFn g_removeOldKills = nullptr;
engine::KillFeed g_killFeed;
std::vector<killrules::Change> g_madeUp; // shown in the next frame

constexpr const char *kDeath = "player_death";
const char *const kEventPlayers[killrules::kRoles] = {"attacker", "userid", "assister"};
const char *const kEventFlags[killrules::kFlags] = {"headshot",      "penetrated",    "noscope",   "thrusmoke", "attackerblind",
                                                    "assistedflash", "dominated", "revenge",   "wipe"};

// Stands in front of the event of a kill and answers what a rule changes. Other parts of the game read the same event,
// so it stays as it is. A made-up kill has none. The order of the functions is that of the game's events.
class KillEvent {
public:
    KillEvent(void *real, const killrules::Change &change) : real_(real), change_(change) {}
    virtual ~KillEvent() {}
    virtual const char *GetName() const { return kDeath; }
    virtual bool IsReliable() const { return Ask<bool>(kIsReliable); }
    virtual bool IsLocal() const { return Ask<bool>(kIsLocal); }
    virtual bool IsEmpty(const char *key) const { return Ask<bool>(kIsEmpty, key); }
    virtual bool GetBool(const char *key, bool usual) const { return AskOr(kGetBool, key, usual); }
    virtual int GetInt(const char *key, int usual) const {
        for (int r = 0; r < killrules::kRoles; r++)
            if (change_.players[r] && !strcmp(key, kEventPlayers[r])) return *change_.players[r];
        for (int f = 0; f < killrules::kFlags; f++)
            if (change_.flags[f] && !strcmp(key, kEventFlags[f])) return *change_.flags[f];
        return AskOr(kGetEventInt, key, usual);
    }
    virtual uint64_t GetUint64(const char *key, uint64_t usual) const { return AskOr(kGetUint64, key, usual); }
    virtual float GetFloat(const char *key, float usual) const { return AskOr(kGetFloat, key, usual); }
    virtual const char *GetString(const char *key, const char *usual) const {
        return change_.weapon && !strcmp(key, "weapon") ? change_.weapon->c_str() : AskOr(kGetEventString, key, usual);
    }
    virtual const wchar_t *GetWideString(const char *key, const wchar_t *usual) const { return AskOr(kGetWideString, key, usual); }
    virtual const void *GetPointer(const char *key) const { return Ask<const void *>(kGetPointer, key); }
    virtual void SetBool(const char *, bool) {}
    virtual void SetInt(const char *, int) {}
    virtual void SetUint64(const char *, uint64_t) {}
    virtual void SetFloat(const char *, float) {}
    virtual void SetString(const char *, const char *) {}
    virtual void SetWideString(const char *, const wchar_t *) {}
    virtual void SetPointer(const char *, const void *) {}
    virtual bool ForEach(void *visitor) const { return Ask<bool>(kForEach, visitor); }

private:
    template <typename R, typename... A> R Ask(int slot, A... args) const {
        return real_ ? sdk::VCall<R, A...>(real_, slot, args...) : R{};
    }
    template <typename T> T AskOr(int slot, const char *key, T usual) const {
        return real_ ? sdk::VCall<T, const char *, T>(real_, slot, key, usual) : usual;
    }
    void *real_;
    const killrules::Change &change_;
};

// While the kill feed handles one kill: the kill, the places of its players in the game's lists, and how often it has
// asked who the person at this computer is, which is the camera while a demo plays. It asks first to compare with the
// victim, then with the killer, then with the helper, and marks the kill for the first that is the same.
struct Handled {
    const killrules::Change *change = nullptr;
    int places[killrules::kRoles] = {};
    void *viewer = nullptr;
    int asked = 0;
} g_handled;

constexpr int kGetPlayerIndex = 85;
using GetIndexFn = int (*)(void *);
GetIndexFn g_getPlayerIndex = nullptr;

int OnGetPlayerIndex(void *self) {
    constexpr killrules::Role kOrder[] = {killrules::kVictim, killrules::kKiller, killrules::kHelper};
    constexpr int kNobody = -1;
    if (self == g_handled.viewer && g_handled.asked < killrules::kRoles) {
        const killrules::Role role = kOrder[g_handled.asked++];
        if (const auto &mark = g_handled.change->marks[role]) return *mark ? g_handled.places[role] : kNobody;
    }
    return g_getPlayerIndex(self);
}

using GetPlayerNameFn = const char *(*)(void *, int);
GetPlayerNameFn g_getPlayerName = nullptr;

const char *OnGetPlayerName(void *self, int place) {
    if (g_handled.change && place > 0)
        for (int role : {killrules::kVictim, killrules::kKiller, killrules::kHelper})
            if (g_handled.change->names[role] && g_handled.places[role] == place) return g_handled.change->names[role]->c_str();
    return g_getPlayerName(self, place);
}

// How long the kill feed keeps a kill, in seconds, and how many times longer if it is marked.
struct KillTimes {
    float seconds, ownFactor;
};
constexpr long kKillTimes = 0x6c;

void ShowInKillFeed(void *feed, void *event, const killrules::Change &change) {
    auto *times = reinterpret_cast<KillTimes *>(static_cast<char *>(feed) + kKillTimes);
    const KillTimes usual = *times;
    engine::KillSeconds wanted = g_killFeed.seconds();
    if (change.seconds) wanted = {*change.seconds, *change.seconds};
    if (usual.seconds > 0 && usual.seconds < 1000 && usual.ownFactor > 0 && usual.ownFactor < 1000) {
        if (wanted.usual > 0) times->seconds = float(wanted.usual);
        if (wanted.own > 0) times->ownFactor = float(wanted.own) / times->seconds;
    }

    KillEvent shown(event, change);
    g_handled = {&change, {}, Viewer(), 0};
    for (int r = 0; r < killrules::kRoles; r++)
        g_handled.places[r] = sdk::VCall<int, int>(Client(), kGetPlayerForUserId, shown.GetInt(kEventPlayers[r], 0));
    if (g_handled.viewer && !g_getPlayerIndex)
        Replace(*reinterpret_cast<void ***>(g_handled.viewer) + kGetPlayerIndex, OnGetPlayerIndex, g_getPlayerIndex);
    g_fireGameEvent(feed, &shown);
    g_handled = {};
    *times = usual;
}

killrules::Kill ReadKill(void *event) {
    killrules::Kill kill;
    auto number = [&](const char *key) { return sdk::VCall<int, const char *, int>(event, kGetEventInt, key, 0); };
    for (int r = 0; r < killrules::kRoles; r++) kill.players[r] = number(kEventPlayers[r]);
    for (int f = 0; f < killrules::kFlags; f++) kill.flags[f] = number(kEventFlags[f]) > 0;
    const char *weapon = sdk::VCall<const char *, const char *, const char *>(event, kGetEventString, "weapon", "");
    kill.weapon = weapon ? weapon : "";
    return kill;
}

void OnKillFeedEvent(void *self, void *event) {
    const char *name = sdk::VCall<const char *>(event, kGetEventName);
    if (!name || strcmp(name, kDeath)) return g_fireGameEvent(self, event);
    const killrules::Change change = g_killFeed.change(ReadKill(event));
    if (change.show) ShowInKillFeed(self, event, change);
}
// The time of the match in seconds, which the client is given when it starts.
float *Clock() {
    static float **globals = []() -> float ** {
        const unsigned char store[] = {0x48, 0x89, 0x1d}; // mov [rip + offset], rbx
        void **table = platform::FindClassTable("client", "9CHLClient", 0);
        auto *code = table ? static_cast<const unsigned char *>(table[0]) : nullptr;
        if (!code || !platform::InSameFile(table, code)) return nullptr;
        for (const unsigned char *at = code; at < code + 0x80; at++) {
            if (memcmp(at, store, sizeof store)) continue;
            int32_t offset;
            memcpy(&offset, at + sizeof store, sizeof offset);
            auto *found = const_cast<unsigned char *>(at + sizeof store + sizeof offset + offset);
            return platform::InSameFile(table, found) ? reinterpret_cast<float **>(found) : nullptr;
        }
        return nullptr;
    }();
    constexpr int kTime = 4;
    return globals && *globals ? *globals + kTime : nullptr;
}

// The same function also makes the empty lines for new kills, so it has to run even when all kills stay. Which of them
// are old, it reads from the clock.
void RemoveOldKills(void *feed) {
    constexpr float kJump = 3, kNoneIsOld = 0, kAllAreOld = 1e9f;
    static float last = 0;
    float *clock = Clock();
    const float now = clock ? *clock : 0;
    const bool jumped = std::fabs(now - std::exchange(last, now)) > kJump;
    if (g_killFeed.expires()) return g_removeOldKills(feed);
    if (!clock) return;
    *clock = jumped ? kAllAreOld : kNoneIsOld;
    g_removeOldKills(feed);
    *clock = now;
}

void OnRemoveOldKills(void *self) {
    std::vector<killrules::Change> madeUp;
    madeUp.swap(g_madeUp);
    for (const killrules::Change &kill : madeUp) ShowInKillFeed(self, nullptr, kill);
    RemoveOldKills(self);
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
    static std::atomic<const unsigned char *> known{nullptr};
    const char *name = g_getFileName(self, buffer, size);
    auto *caller = static_cast<const unsigned char *>(__builtin_return_address(0));
    if (!name || (caller != known && !BeginsSound(caller))) return name;
    known = caller;
    return g_soundPlays(name) ? name : kNoSound;
}

bool ReadPlayer(int slot, PlayerInfo &info) {
    info = {};
    if (!sdk::VCall<bool, int, void *>(Client(), kGetPlayerInfo, slot, &info)) return false;
    info.name[sizeof info.name - 1] = 0;
    return !info.isGotv;
}
// The place in the game's lists of the player whose view is shown, or 0.
int WatchedPlace() {
    void *viewer = Viewer();
    if (!viewer || sdk::VCall<int>(viewer, kGetObserverMode) != engine::kFirstPerson) return 0;
    void *target = sdk::VCall<void *>(viewer, kGetObserverTarget);
    for (int slot = 1; target && slot <= kMostPlayers; slot++)
        if (Entity(slot) == target) return slot;
    return 0;
}

ConVarView *FindVar(const char *name) {
    auto getFactory = reinterpret_cast<sdk::CreateInterfaceFn (*)()>(dlsym(RTLD_DEFAULT, "VStdLib_GetICVarFactory"));
    void *cvar = getFactory ? getFactory()("VEngineCvar007", nullptr) : nullptr;
    auto *var = cvar ? sdk::VCall<ConVarView *>(cvar, sdk::kFindVar, name) : nullptr;
    return var && var->parent && var->parent->stringValue ? var->parent : nullptr;
}

engine::MatchClock g_matchClock;
constexpr double kClockSteps = 0.1; // ticks
constexpr double kMostBehind = 64;

// While a demo plays, the last news from the server are at most a few ticks older than the demo's tick, and often
// just as old. So the largest difference is the server's tick at the start of the demo.
void LearnMatchClock(const engine::Demo &demo, const Globals &globals) {
    constexpr int kEnough = 5, kMostCandidates = 64, kMostWrong = 120;
    static std::map<int, int> seen;
    static int lastTick = 0, lastTotal = 0, calm = 0, wrong = 0;
    auto forget = [&] { seen.clear(), g_matchClock.start = -1, wrong = 0; };
    if (demo.totalTicks != std::exchange(lastTotal, demo.totalTicks)) forget();
    const int step = demo.tick - std::exchange(lastTick, demo.tick);
    calm = demo.playing && demo.inGame && step >= 0 && step <= 16 ? calm + 1 : 0;
    if (calm < kEnough || !(globals.intervalPerTick > 0)) return;
    g_matchClock.rate = 1 / double(globals.intervalPerTick);
    const int start = int(std::lround(sdk::VCall<float>(Client(), kGetLastTimeStamp) * g_matchClock.rate)) - demo.tick;
    if (seen.size() > kMostCandidates) seen.clear();
    if (++seen[start] >= kEnough && start > g_matchClock.start) g_matchClock.start = start;
    const double behind = demo.tick + g_matchClock.start - globals.currentTime * g_matchClock.rate;
    wrong = g_matchClock.start >= 0 && std::fabs(behind) > kMostBehind ? wrong + 1 : 0;
    if (wrong > kMostWrong) forget();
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

bool GetCvarNumber(const char *name, double &value) {
    ConVarView *var = FindVar(name);
    if (!var) return false;
    const uint32_t key = uint32_t(reinterpret_cast<uintptr_t>(var)), bits = var->floatValue ^ key;
    float number;
    memcpy(&number, &bits, sizeof number);
    if (!std::isfinite(number) || int(var->intValue ^ key) != int(number)) return false; // not stored the way this code expects
    value = number;
    return true;
}

bool OverrideCvar(const char *name, double value) {
    double current;
    if (!GetCvarNumber(name, current)) return false;
    ConVarView *var = FindVar(name);
    const uint32_t key = uint32_t(reinterpret_cast<uintptr_t>(var));
    const float number = float(value);
    uint32_t bits;
    memcpy(&bits, &number, sizeof bits);
    var->floatValue = bits ^ key;
    var->intValue = uint32_t(int(number)) ^ key;
    return true;
}

MatchClock GetMatchClock() { return g_matchClock; }

double GetPictureTick() {
    static const Globals *globals = nullptr;
    static double behind = 0;
    if (!globals) globals = FindGlobals();
    const Demo demo = GetDemo();
    if (!globals) return demo.tick;
    const double between = globals->interpolation, tick = demo.tick + (between >= 0 && between <= 1 ? between : 0);
    LearnMatchClock(demo, *globals);
    if (g_matchClock.start < 0) return tick;
    // The clock has visible steps in slow motion. While the demo plays on, it stays equally far behind.
    const double now = tick + g_matchClock.start - globals->currentTime * g_matchClock.rate;
    if (std::fabs(now - behind) > kClockSteps) behind = now;
    return std::fabs(behind) < kMostBehind ? tick - behind : tick;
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

std::string GetMap() {
    if (!Client() || !sdk::VCall<bool>(Client(), kIsInGame)) return "";
    const char *name = sdk::VCall<const char *>(Client(), kGetLevelNameShort);
    const std::string map = name ? name : "";
    return map.substr(map.rfind('/') + 1);
}

bool StopFrameTime(bool stop) {
    static float usual[2] = {};
    float *clock = Clock();
    if (!clock) return false;
    auto *globals = reinterpret_cast<Globals *>(clock - offsetof(Globals, currentTime) / sizeof(float));
    float *const times[] = {&globals->absoluteFrameTime, &globals->frameTime};
    for (int i = 0; i < 2; i++) {
        if (stop) usual[i] = *times[i];
        *times[i] = stop ? 0 : usual[i];
    }
    return true;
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
    const std::vector<int> keys = SpectatorKeys();
    for (int slot = 1; slot <= kMostPlayers && Client(); slot++) {
        PlayerInfo info;
        if (ReadPlayer(slot, info)) players.push_back({info.isBot ? 0 : info.steamId, info.name, info.userId, keys[size_t(slot)], slot});
    }
    return players;
}

void *GetEntity(int place) { return Entity(place); }

uint64_t GetWatchedPlayer() {
    PlayerInfo info;
    const int place = WatchedPlace();
    return place && ReadPlayer(place, info) && !info.isBot ? info.steamId : 0;
}

int GetWatchedUserId() {
    PlayerInfo info;
    const int place = WatchedPlace();
    return place && ReadPlayer(place, info) ? info.userId : 0;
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

bool HookKills(const KillFeed &feed) {
    if (g_killFeed.change) return false;
    void **table = platform::FindClassTable("client", "20CCSGO_HudDeathNotice", kKillFeedEvents);
    if (!table || !ResourceTable()) return false;
    g_killFeed = feed;
    return Replace(ResourceTable() + kGetPlayerName, OnGetPlayerName, g_getPlayerName) &&
           Replace(table + kFireGameEvent, OnKillFeedEvent, g_fireGameEvent) &&
           Replace(table + kRemoveOldKills, OnRemoveOldKills, g_removeOldKills);
}

void ShowKill(const killrules::Change &kill) { g_madeUp.push_back(kill); }

bool HookSounds(bool (*plays)(const char *)) {
    if (g_soundPlays) return false;
    void **table = platform::FindClassTable("engine", "9CSfxTable", 0);
    if (!table) return false;
    g_soundPlays = plays;
    return Replace(table + kGetFileName, OnGetFileName, g_getFileName);
}

} // namespace engine
