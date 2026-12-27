#include "passes.h"
#include "../platform/class_table.h"
#include "../platform/drawing.h"
#include "engine.h"
#include "framebuffer.h"
#include "materials.h"
#include "sdk.h"
#include <cstring>
#include <optional>
#include <string>
#include <unordered_map>

namespace {

using framebuffer::Copy;
using materials::Class;
using platform::Act;

enum ViewRenderSlot { kRenderView = 6, kPreHud = 40 };
enum RenderContextSlot { kBind = 9, kDepthRange = 11 };
enum MaterialSlot { kGetName = 0, kGetTextureGroupName = 1, kGetShaderName = 49 };
enum WhatToDraw { kDrawHeldWeapon = 1, kDrawHud = 2 };
constexpr uint32_t kBlack = 0xff000000, kWhite = 0xffffffff;
// The held weapon is drawn into this front part of the depth.
constexpr float kLeastWeaponDepth = 0.05f, kMostWeaponDepth = 0.5f;

// The start of the game's description of a view.
struct View {
    char other[0x10];
    int width, unscaledWidth, height;
    char more[0xd8 - 0x1c];
    float nearest, farthest;
    char rest[0x150 - 0xe0];
    uint16_t flags;
};
constexpr uint16_t kBloomAndToneMapping = 4;
static_assert(offsetof(View, nearest) == 0xd8 && offsetof(View, flags) == 0x150, "as in the game");

using RenderViewFn = void (*)(void *, View *, const void *, int, int);
using PreHudFn = void (*)(void *, const void *);
using BindFn = void (*)(void *, void *, void *);
using DepthRangeFn = void (*)(void *, float, float);
RenderViewFn g_renderView = nullptr;
PreHudFn g_preHud = nullptr;
BindFn g_bind = nullptr;
DepthRangeFn g_depthRange = nullptr;

enum class Pass { Usual, WithoutWeapon, World, Players, Hud };
enum Stage { kPlayers, kEffects, kWeapon, kStages };

// The game can draw with a thread of its own. What that one does is not touched.
thread_local bool t_drawing = false;
Pass g_pass = Pass::Usual;
int g_stage = kPlayers;
bool g_overWhite = false, g_beforeHud = true, g_cleared = false, g_weaponSeen = false;
void *g_target = nullptr, *g_mainTarget = nullptr;
std::optional<Class> g_drawn; // what the material that is set now draws
std::optional<GLuint> g_main; // the picture that becomes the window
std::optional<GLuint> g_maybeMain;

struct Known {
    std::string name;
    Class is;
};
std::unordered_map<void *, Known> g_known;

layers::Plan g_plan;
bool g_wanted = false, g_wantsUsual = false;
const cutout::Bgra *(*g_instead)(const passes::Frame &) = nullptr;
passes::Frame g_frame;
bool g_hasFrame = false;

struct Copies {
    Copy usual, clean, withoutWeapon, withoutWeaponHud, world, worldHud, stages[kStages][2], hud[2];
    Copy depth{Copy::Depth}, depthWithoutWeapon{Copy::Depth}, worldDepth{Copy::Depth};
};
Copies &All() {
    static Copies copies;
    return copies;
}

void Take(Copy &copy) { copy.Take(*g_main, g_frame.width, g_frame.height); }

// In a pass for players the parts are copied one after the other, each alone on black or white.
void NextStage(int stage) {
    for (; g_stage < stage; g_stage++) {
        Take(All().stages[g_stage][g_overWhite]);
        framebuffer::Fill(*g_main, g_overWhite);
    }
}

Act Decide(Class is) {
    const bool figure = is == Class::Figure;
    switch (g_pass) {
    case Pass::Usual:
    case Pass::WithoutWeapon: return Act::Show;
    case Pass::World: return figure || is == Class::Glow ? Act::Hide : Act::Show;
    case Pass::Hud: return g_beforeHud ? Act::Hide : Act::Show;
    case Pass::Players: break;
    }
    if (figure) return g_stage == kEffects ? Act::Hide : Act::Show;
    if (is == Class::Screen || is == Class::Glow) return Act::Hide;
    if (is == Class::Effect) return g_stage == kWeapon ? Act::Hide : Act::Show;
    return is == Class::Special ? Act::Show : Act::Cover;
}

Act BeforeDrawing() {
    if (!t_drawing || !g_drawn) return Act::Show;
    if (g_pass == Pass::Players && g_stage == kPlayers && *g_drawn == Class::Effect && g_target == g_mainTarget) NextStage(kEffects);
    return Decide(*g_drawn);
}

void AfterDrawing() {
    if (!t_drawing || g_main || g_target != g_mainTarget) return;
    (g_drawn == Class::World || g_drawn == Class::Figure ? g_main : g_maybeMain) = framebuffer::Current();
}

void OnTarget(void *picture) {
    if (!t_drawing) return;
    if (!g_mainTarget) g_mainTarget = picture;
    g_target = picture;
}

const uint32_t *OnClear() {
    static uint32_t color;
    if (!t_drawing || g_pass != Pass::Players || g_cleared || g_target != g_mainTarget) return nullptr;
    g_cleared = true;
    color = g_overWhite ? kWhite : kBlack;
    return &color;
}

void OnBind(void *context, void *material, void *proxy) {
    g_bind(context, material, proxy);
    if (!t_drawing || !material) return;
    const char *name = sdk::VCall<const char *>(material, kGetName);
    Known &known = g_known[material];
    if (known.name.empty() || known.name != name) { // another map can put another material into the same place
        const char *group = sdk::VCall<const char *>(material, kGetTextureGroupName), *shader = sdk::VCall<const char *>(material, kGetShaderName);
        known = {name, materials::ClassOf(name, group ? group : "", shader ? shader : "")};
    }
    g_drawn = known.is;
}

void OnDepthRange(void *context, float from, float to) {
    if (t_drawing && g_main && to > kLeastWeaponDepth && to < kMostWeaponDepth && !g_weaponSeen) {
        g_weaponSeen = true;
        if (g_pass == Pass::Players) NextStage(kWeapon);
        if (g_pass == Pass::Usual && g_plan.depthWithoutWeapon) Take(All().depthWithoutWeapon);
    }
    g_depthRange(context, from, to);
}

// Everything but the HUD is drawn.
void OnPreHud(void *self, const void *view) {
    g_preHud(self, view);
    if (!t_drawing) return;
    g_beforeHud = false;
    if (g_pass == Pass::Hud) return platform::Fill(g_overWhite ? kWhite : kBlack);
    if (!g_main) g_main = g_maybeMain; // inside a wall the camera sees no part of the map
    if (!g_main) return;
    Copies &all = All();
    if (g_pass == Pass::Usual) {
        if (g_plan.clean) Take(all.clean);
        if (g_plan.depth) Take(all.depth);
        if (g_plan.depthWithoutWeapon && !g_weaponSeen) Take(all.depthWithoutWeapon);
    } else if (g_pass == Pass::WithoutWeapon) Take(all.withoutWeapon);
    else if (g_pass == Pass::World) {
        Take(all.world);
        if (g_plan.worldDepth) Take(all.worldDepth);
    }
}

struct Call {
    void *self;
    View *view;
    const void *hud;
    int clear, what;

    void Draw(Pass pass, bool overWhite, int without) const {
        g_pass = pass, g_overWhite = overWhite, g_stage = kPlayers;
        g_beforeHud = true, g_cleared = g_weaponSeen = false;
        g_mainTarget = g_target = nullptr;
        g_drawn.reset();
        t_drawing = true;
        g_renderView(self, view, hud, clear, what & ~without);
        if (pass == Pass::Players) NextStage(kStages);
        t_drawing = false;
    }
};

void DrawPasses(const Call &call) {
    Copies &all = All();
    if (g_plan.withoutWeapon) {
        call.Draw(Pass::WithoutWeapon, false, kDrawHeldWeapon | (g_plan.withoutWeaponHud ? 0 : kDrawHud));
        if (g_plan.withoutWeaponHud) Take(all.withoutWeaponHud);
    }
    if (g_plan.world) {
        call.Draw(Pass::World, false, g_plan.worldHud ? 0 : kDrawHud);
        if (g_plan.worldHud) Take(all.worldHud);
    }
    if (g_plan.players) {
        const uint16_t flags = call.view->flags;
        call.view->flags = uint16_t(flags & ~kBloomAndToneMapping);
        for (const bool white : {false, true}) call.Draw(Pass::Players, white, kDrawHud);
        call.view->flags = flags;
    }
    if (g_plan.hud)
        for (const bool white : {false, true}) {
            call.Draw(Pass::Hud, white, 0);
            Take(all.hud[white]);
        }
}

bool ReadCopies() {
    Copies &all = All();
    passes::Frame &f = g_frame;
    const layers::Plan &p = g_plan;
    auto both = [](Copy (&copies)[2], cutout::Both &into) { return copies[0].Read(into.black) && copies[1].Read(into.white); };
    return (!g_wantsUsual || all.usual.Read(f.usual)) && (!p.clean || all.clean.Read(f.clean)) && (!p.depth || all.depth.Read(f.depth)) &&
           (!p.depthWithoutWeapon || all.depthWithoutWeapon.Read(f.depthWithoutWeapon)) &&
           (!p.withoutWeapon || all.withoutWeapon.Read(f.withoutWeapon)) && (!p.withoutWeaponHud || all.withoutWeaponHud.Read(f.withoutWeaponHud)) &&
           (!p.world || all.world.Read(f.world)) && (!p.worldHud || all.worldHud.Read(f.worldHud)) && (!p.worldDepth || all.worldDepth.Read(f.worldDepth)) &&
           (!p.players || (both(all.stages[kPlayers], f.figures.players) && both(all.stages[kEffects], f.figures.effects) &&
                           both(all.stages[kWeapon], f.figures.weapon))) &&
           (!p.hud || both(all.hud, f.hud));
}

void OnRenderView(void *self, View *view, const void *hud, int clear, int what) {
    const engine::Demo demo = engine::GetDemo();
    if (!g_wanted || !(what & kDrawHud) || !demo.playing || !demo.inGame) {
        g_hasFrame = false;
        return g_renderView(self, view, hud, clear, what);
    }
    const Call call{self, view, hud, clear, what};
    g_frame.width = view->width, g_frame.height = view->height;
    g_frame.nearest = view->nearest, g_frame.farthest = view->farthest;
    g_main.reset();
    g_maybeMain.reset();
    platform::HoldHudClock(true);
    call.Draw(Pass::Usual, false, 0);
    // Without the main picture the game still draws with another thread, or shows a loading screen.
    if (g_main) {
        Take(All().usual);
        engine::StopFrameTime(true);
        DrawPasses(call);
        engine::StopFrameTime(false);
        if (g_plan.Passes()) All().usual.PutBack(*g_main);
        g_hasFrame = ReadCopies();
        g_frame.number++;
        if (const cutout::Bgra *picture = g_hasFrame && g_instead ? g_instead(g_frame) : nullptr)
            framebuffer::Show(*picture, g_frame.width, g_frame.height, *g_main, g_frame.width, g_frame.height);
    }
    platform::HoldHudClock(false);
}

} // namespace

namespace passes {

bool Hook() {
    static bool tried = false, hooked = false;
    if (std::exchange(tried, true)) return hooked;
    void **view = platform::FindClassTable("client", "13CCSViewRender", 0), **context = platform::FindClassTable("materialsystem", "17CMatRenderContext", 0);
    if (!view || !context || !engine::StopFrameTime(true)) return false;
    engine::StopFrameTime(false);
    return hooked = platform::WatchDrawing({BeforeDrawing, AfterDrawing, OnTarget, OnClear}) && platform::Replace(context + kBind, OnBind, g_bind) &&
                    platform::Replace(context + kDepthRange, OnDepthRange, g_depthRange) && platform::Replace(view + kPreHud, OnPreHud, g_preHud) &&
                    platform::Replace(view + kRenderView, OnRenderView, g_renderView);
}

void Want(const layers::Plan &plan, bool usual) { g_plan = plan, g_wantsUsual = usual, g_wanted = true; }
void Stop() { g_wanted = g_hasFrame = false; }
const Frame *Latest() { return g_hasFrame ? &g_frame : nullptr; }
void ShowInstead(const cutout::Bgra *(*picture)(const Frame &)) { g_instead = picture; }

} // namespace passes
