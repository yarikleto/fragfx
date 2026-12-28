#include "owners.h"
#include "../platform/class_table.h"
#include "engine.h"
#include "sdk.h"
#include <atomic>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace {

constexpr int kMostPlayers = 64, kMostThings = 4096;
constexpr int kGetAllClasses = 8, kGetModelName = 4; // of VClient018 and VModelInfoClient004
// Things that can be drawn have a second table of functions, which begins here.
constexpr long kDrawable = 8;
enum DrawableSlot { kGetModel = 8, kGetFastDrawing = 45 };

// How the game describes the values that it gets from the server.
struct Table;
struct Value {
    const char *name;
    char other[0x40 - 0x08];
    const Table *table;
    int offset;
    char rest[0x60 - 0x4c];
};
struct Table {
    const Value *values;
    int count;
};
struct ClientClass {
    void *functions[2];
    const char *name;
    const Table *table;
    const ClientClass *next;
};
static_assert(sizeof(Value) == 0x60 && offsetof(Value, table) == 0x40 && offsetof(Value, offset) == 0x48, "as in the game");

int OffsetIn(const Table &table, const char *name) {
    for (int i = 0; i < table.count; i++) {
        const Value &value = table.values[i];
        if (!strcmp(value.name, name)) return value.offset;
        if (!value.table || !value.table->count || value.name[0] == '0') continue; // a list
        if (const int inside = OffsetIn(*value.table, name)) return value.offset + inside;
    }
    return 0;
}

int Offset(const char *className, const char *name) {
    auto factory = platform::FindFactory("client");
    void *client = factory ? factory("VClient018", nullptr) : nullptr;
    for (auto *c = client ? sdk::VCall<const ClientClass *>(client, kGetAllClasses) : nullptr; c; c = c->next)
        if (!strcmp(c->name, className)) return OffsetIn(*c->table, name);
    return 0;
}

struct {
    int team, owner, parent, ragdoll, viewModel;
} g_offsets;

template <typename T> T At(const void *thing, int offset) {
    T value;
    memcpy(&value, static_cast<const char *>(thing) + offset, sizeof value);
    return value;
}

using FastDrawingFn = void *(*)(void *);
using Originals = std::unordered_map<void **, FastDrawingFn>;
std::atomic<const Originals *> g_originals{new Originals}; // old ones are kept, because other threads may still read them
std::atomic<bool> g_nameEverything{false};
std::unordered_map<const void *, int> g_players;

void *OnGetFastDrawing(void *drawable) {
    return g_nameEverything ? nullptr : g_originals.load()->at(*static_cast<void ***>(drawable))(drawable);
}

void HookClassOf(void *thing) {
    void **table = *reinterpret_cast<void ***>(static_cast<char *>(thing) + kDrawable);
    const Originals &known = *g_originals;
    if (known.count(table)) return;
    auto *more = new Originals(known);
    void *original = table[kGetFastDrawing];
    (*more)[table] = reinterpret_cast<FastDrawingFn>(original);
    g_originals = more;
    FastDrawingFn same = nullptr;
    platform::Replace(table + kGetFastDrawing, OnGetFastDrawing, same);
}

int PlayerOf(const void *thing) {
    constexpr int kMostSteps = 5;
    constexpr uint32_t kNobody = ~0u, kPlace = 0xfff;
    for (int step = 0; thing && step < kMostSteps; step++) {
        const auto player = g_players.find(thing);
        if (player != g_players.end()) return player->second;
        const char *name = platform::ClassName(thing);
        const bool isRagdoll = strstr(name, "Ragdoll"), isViewModel = strstr(name, "ViewModel");
        uint32_t next = At<uint32_t>(thing, isRagdoll ? g_offsets.ragdoll : isViewModel ? g_offsets.viewModel : g_offsets.parent);
        if (next == kNobody && !isRagdoll && !isViewModel) next = At<uint32_t>(thing, g_offsets.owner);
        if (next == kNobody) return 0;
        thing = engine::GetEntity(int(next & kPlace));
    }
    return 0;
}

const char *ModelOf(void *thing) {
    static void *models = [] {
        auto factory = platform::FindFactory("engine");
        return factory ? factory("VModelInfoClient004", nullptr) : nullptr;
    }();
    const void *model = models ? sdk::VCall<const void *>(static_cast<char *>(thing) + kDrawable, kGetModel) : nullptr;
    const char *name = model ? sdk::VCall<const char *>(models, kGetModelName, model) : nullptr;
    return name ? name : "";
}

} // namespace

namespace owners {

bool Hook() {
    static const bool found = [] {
        g_offsets = {Offset("CBaseEntity", "m_iTeamNum"), Offset("CBaseEntity", "m_hOwnerEntity"), Offset("CBaseEntity", "moveparent"),
                     Offset("CCSRagdoll", "m_hPlayer"), Offset("CBaseViewModel", "m_hOwner")};
        return g_offsets.team && g_offsets.owner && g_offsets.parent && g_offsets.ragdoll && g_offsets.viewModel;
    }();
    return found;
}

void Learn() {
    g_players.clear();
    for (int place = 1; place < kMostThings; place++) {
        void *thing = engine::GetEntity(place);
        if (!thing) continue;
        if (place <= kMostPlayers) g_players[thing] = place;
        HookClassOf(thing);
    }
}

void NameEverything(bool on) { g_nameEverything = on; }

Owner Of(void *drawn, void *wanted) {
    void *thing = drawn ? drawn : platform::WholeObject("client", wanted);
    if (!thing || !platform::ClassName(thing)[0]) return {};
    Owner owner;
    owner.player = PlayerOf(thing);
    if (const void *player = owner.player ? engine::GetEntity(owner.player) : nullptr) owner.team = At<int>(player, g_offsets.team);
    if (drawn) owner.model = ModelOf(drawn);
    return owner;
}

} // namespace owners
