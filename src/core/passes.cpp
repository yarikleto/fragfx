#include "passes.h"
#include "../platform/class_table.h"
#include "../platform/drawing.h"
#include "blur.h"
#include "effectdrawing.h"
#include "engine.h"
#include "exposure.h"
#include "framebuffer.h"
#include "owners.h"
#include "painting.h"
#include "players.h"
#include "sdk.h"
#include "sum.h"
#include "text.h"
#include "variables.h"
#include <algorithm>
#include <cstring>
#include <deque>
#include <optional>
#include <string>
#include <unordered_map>

namespace {

using framebuffer::Copy;
using materials::Class;
using platform::Act;

enum ViewRenderSlot { kRenderView = 6, kGetDrawnThing = 28, kPreHud = 40, kDrawVeil = 42, kShowsHiddenParts = 43 };
constexpr int kDrawOverAll = 29;
constexpr int kFindMaterial = 84;
constexpr size_t kVeilPlace = 0x648;
enum RenderContextSlot { kBind = 9, kDepthRange = 11 };
enum MaterialSlot { kGetName = 0, kGetTextureGroupName = 1, kGetShaderName = 49 };
enum WhatToDraw { kDrawHeldWeapon = 1, kDrawHud = 2 };
constexpr uint32_t kBlack = 0xff000000, kWhite = 0xffffffff;
constexpr float kLeastWeaponDepth = 0.05f, kMostWeaponDepth = 0.5f;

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
using DrawVeilFn = void (*)(void *, bool);
using ShowsHiddenPartsFn = bool (*)(void *);
using DrawOverAllFn = void (*)(void *, uint8_t *, void *, bool);
DrawVeilFn g_drawVeil = nullptr;
ShowsHiddenPartsFn g_showsHiddenParts = nullptr;
DrawOverAllFn g_drawOverAll = nullptr;
RenderViewFn g_renderView = nullptr;
PreHudFn g_preHud = nullptr;
BindFn g_bind = nullptr;
DepthRangeFn g_depthRange = nullptr;

enum class Pass { Main, WithoutWeapon, World, Players, Hud };
enum Stage { kPlayers, kEffects, kWeapon, kStages };

thread_local bool t_drawing = false;
Pass g_pass = Pass::Main;
int g_stage = kPlayers;
bool g_overWhite = false, g_beforeHud = true, g_cleared = false, g_weaponSeen = false;
void *g_target = nullptr, *g_mainTarget = nullptr;
std::optional<Class> g_drawn;
std::optional<GLuint> g_main;
std::optional<GLuint> g_maybeMain;

constexpr uint64_t kUnknown = ~0ull;
struct Known {
    std::string name, group, shader;
    materials::Part part;
    Class is;
    unsigned version = 0;
    std::vector<uint64_t> fits;
};
std::unordered_map<void *, Known> g_known;
const Known *g_material = nullptr;
void *g_wantsMaterial = nullptr, *g_view = nullptr;
looks::Shown g_shown = looks::Shown::Show;
bool g_drawsVeil = false;

layers::Plan g_plan;
unsigned g_version = 1;
exposure::State g_exposure;
bool g_wanted = false;
std::optional<passes::Question> g_question;
std::vector<passes::Hit> g_hits;
const cutout::Bgra *(*g_instead)() = nullptr;
passes::Frame g_frame;
bool g_hasFrame = false, g_hasDrawn = false;
shutter::Part g_part;

struct Copies {
    sum::Copy usual, clean, withoutWeapon, withoutWeaponHud, world, worldHud;
    struct Cover : sum::Copy { Cover() : Copy(sum::Values::Stored) {} } stages[kStages][2], hud[2];
    Copy stagesInMiddle[kStages][2];
    Copy depth{Copy::Depth}, depthWithoutWeapon{Copy::Depth}, worldDepth{Copy::Depth};
    std::deque<Copy> made;
};
std::deque<Copies> &g_copies = *new std::deque<Copies>;
std::vector<effectdrawing::Use> g_uses;
constexpr int kUnderHud = 3;

struct {
    size_t place = 0;
    const layers::Scene *scene = nullptr;
    bool drawsMain = true;
    std::vector<int> players;
    std::vector<painting::Paint> paints;
    std::vector<void *> swaps;

    Copies &To() const { return g_copies[place]; }
    const looks::Look &Look() const { return scene->look; }
} g_now;

void *FindMaterial(const std::string &name) {
    static void *system = [] {
        auto factory = platform::FindFactory("materialsystem");
        return factory ? factory("VMaterialSystem080", nullptr) : nullptr;
    }();
    void *material = system ? sdk::VCall<void *, const char *, const char *, bool, const char *>(system, kFindMaterial, name.c_str(), "Other textures", false, nullptr) : nullptr;
    const char *found = material ? sdk::VCall<const char *>(material, kGetName) : nullptr;
    return found && !strcasecmp(found, name.c_str()) ? material : nullptr;
}

painting::Paint PaintOf(const looks::Rule &rule) {
    painting::Paint paint;
    auto put = [](const looks::Color &color, float (&into)[4]) { into[0] = float(color.red), into[1] = float(color.green), into[2] = float(color.blue); };
    if (rule.color) put(*rule.color, paint.color), paint.color[3] = 1;
    if (rule.tint) put(*rule.tint, paint.tint);
    paint.tint[3] = float(rule.opacity);
    return paint;
}

void Begin(const layers::Scene &scene, size_t place, bool drawsMain) {
    const looks::Rules &rules = scene.look.rules;
    g_now.place = place, g_now.scene = &scene, g_now.drawsMain = drawsMain;
    g_now.players.assign(rules.size(), 0);
    g_now.paints.clear();
    g_now.swaps.clear();
    const bool aboutPlayers = std::any_of(rules.begin(), rules.end(), [](const looks::Rule &rule) { return rule.player.has_value(); });
    const std::vector<engine::Player> inMatch = aboutPlayers ? engine::GetPlayers() : std::vector<engine::Player>{};
    for (size_t i = 0; i < rules.size(); i++) {
        g_now.paints.push_back(PaintOf(rules[i]));
        g_now.swaps.push_back(rules[i].swap.empty() ? nullptr : FindMaterial(rules[i].swap));
        if (!rules[i].player) continue;
        const engine::Player *player = players::Find(inMatch, *rules[i].player);
        g_now.players[i] = player ? player->place : -1;
    }
}

owners::Owner OwnerNow() {
    if (materials::IsTrail(g_material->name.c_str())) return {};
    return owners::Of(sdk::VCall<void *>(g_view, kGetDrawnThing), g_wantsMaterial);
}

int RuleFor(Known &known) {
    const looks::Rules &rules = g_now.Look().rules;
    if (rules.empty() || !g_beforeHud) return -1;
    if (std::exchange(known.version, g_version) != g_version) known.fits.assign(g_plan.scenes.size() + 1, kUnknown);
    uint64_t &fits = known.fits[g_now.place];
    if (fits == kUnknown) {
        fits = 0;
        for (size_t i = 0; i < rules.size(); i++)
            fits |= uint64_t(looks::Fits(rules[i], known.part, known.name.c_str(), known.group.c_str(), known.shader.c_str())) << i;
    }
    std::optional<owners::Owner> owner;
    for (size_t i = 0; i < rules.size(); i++) {
        if (!(fits >> i & 1)) continue;
        const looks::Rule &rule = rules[i];
        if (!rule.NeedsOwner()) return int(i);
        if (!owner) owner = OwnerNow();
        if (rule.player && owner->player != g_now.players[i]) continue;
        if (rule.team != looks::Team::Any && owner->team != int(rule.team)) continue;
        if (rule.model.empty() || text::Fits(rule.model, owner->model)) return int(i);
    }
    return -1;
}

std::vector<effectdrawing::Use> UsesOf(const layers::Plan &plan) {
    std::vector<effectdrawing::Use> uses;
    for (const layers::Scene &scene : plan.scenes) {
        for (const layers::Made &made : scene.made) uses.push_back({made.effects, scene.look, int(made.base)});
        if (scene.effects.IsOff()) continue;
        for (const layers::Base base : {layers::Base::Clean, layers::Base::WithoutWeapon, layers::Base::World})
            if (scene.Has(base)) uses.push_back({scene.effects, scene.look, int(base) + kUnderHud});
    }
    return uses;
}

GLuint DrawEffects(const layers::Scene &scene, const presets::Choice &effects, layers::Base base, bool underHud, GLuint picture) {
    const int pass = int(base) + (underHud ? kUnderHud : 0);
    const auto use = std::find_if(g_uses.begin(), g_uses.end(), [&](const effectdrawing::Use &one) { return one.pass == pass && one.choice == effects && looks::Same(one.look, scene.look); });
    return effectdrawing::Draw(size_t(use - g_uses.begin()), picture, g_frame.width, g_frame.height);
}

void AddEffects(layers::Base base, GLuint picture) {
    const layers::Scene &scene = *g_now.scene;
    std::deque<Copy> &into = g_now.To().made;
    if (into.size() < scene.made.size()) into.resize(scene.made.size());
    for (size_t i = 0; i < scene.made.size(); i++)
        if (scene.made[i].base == base) into[i].Take(DrawEffects(scene, scene.made[i].effects, base, false, picture), g_frame.width, g_frame.height);
    if (scene.effects.IsOff()) return;
    const GLuint made = DrawEffects(scene, scene.effects, base, true, picture);
    if (made != *g_main) framebuffer::Put(made, *g_main, g_frame.width, g_frame.height);
}

void Take(sum::Copy &copy) { copy.Take(*g_main, g_frame.width, g_frame.height, g_part); }
void TakeInMiddle(Copy &copy) {
    if (g_part.IsMiddle()) copy.Take(*g_main, g_frame.width, g_frame.height);
}
void AddEffectsToSum(layers::Base base, sum::Copy &pictures) {
    const std::vector<layers::Made> &made = g_now.scene->made;
    if (std::none_of(made.begin(), made.end(), [&](const layers::Made &one) { return one.base == base; })) return;
    if (g_part.IsMiddle()) pictures.KeepDepth(*g_main, g_frame.width, g_frame.height);
    if (g_part.IsLast()) AddEffects(base, pictures.Picture());
}

void NextStage(int stage) {
    for (; g_stage < stage; g_stage++) {
        Take(g_now.To().stages[g_stage][g_overWhite]);
        if (g_plan.isBlurred && g_now.scene->playersInMiddle) TakeInMiddle(g_now.To().stagesInMiddle[g_stage][g_overWhite]);
        framebuffer::Fill(*g_main, g_overWhite);
    }
}

Act DecideByPass(Class is) {
    const bool figure = is == Class::Figure;
    switch (g_pass) {
    case Pass::Main:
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

Act Decide(Class is) {
    const Act act = DecideByPass(is);
    if (g_pass == Pass::World && is == Class::Figure && g_shown == looks::Shown::Cover) return Act::Cover;
    if (act == Act::Hide || g_shown == looks::Shown::Show) return act;
    return g_shown == looks::Shown::Hide ? Act::Hide : Act::Cover;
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

Known &Learn(void *material) {
    const char *name = sdk::VCall<const char *>(material, kGetName);
    Known &known = g_known[material];
    if (known.name.empty() || known.name != name) {
        const char *group = sdk::VCall<const char *>(material, kGetTextureGroupName), *shader = sdk::VCall<const char *>(material, kGetShaderName);
        known = {name, group ? group : "", shader ? shader : "", {}, {}, 0, {}};
        known.part = materials::PartOf(name, known.group.c_str(), known.shader.c_str());
        known.is = materials::ClassOf(name, known.group.c_str(), known.shader.c_str());
    }
    return known;
}

void OnBind(void *context, void *material, void *wants) {
    if (!t_drawing || !material) return g_bind(context, material, wants);
    Known &known = Learn(material);
    g_drawn = known.is, g_material = &known, g_wantsMaterial = wants;
    const int place = RuleFor(known);
    const looks::Rule *rule = place < 0 ? nullptr : &g_now.Look().rules[size_t(place)];
    g_shown = rule ? rule->shown : looks::Shown::Show;
    const bool isColored = rule && g_shown == looks::Shown::Show && (rule->color || rule->tint || rule->opacity < 1);
    painting::Use(isColored ? &g_now.paints[size_t(place)] : nullptr);
    void *other = rule ? g_now.swaps[size_t(place)] : nullptr;
    const char *shader = other ? sdk::VCall<const char *>(other, kGetShaderName) : nullptr;
    g_bind(context, shader && materials::CanSwap(known.shader.c_str(), shader) ? other : material, wants);
}

bool GivesDepth() { return g_pass == Pass::Main || (g_pass == Pass::Players && !g_overWhite && !g_now.drawsMain); }

void OnDepthRange(void *context, float from, float to) {
    if (t_drawing && g_main && to > kLeastWeaponDepth && to < kMostWeaponDepth && !g_weaponSeen) {
        g_weaponSeen = true;
        if (g_pass == Pass::Players) NextStage(kWeapon);
        if (GivesDepth() && g_now.scene->depthWithoutWeapon) TakeInMiddle(g_now.To().depthWithoutWeapon);
    }
    g_depthRange(context, from, to);
}

void OnDrawVeil(void *self, bool value) {
    g_drawsVeil = t_drawing;
    g_drawVeil(self, value);
    g_drawsVeil = false;
}
void OnDrawOverAll(void *self, uint8_t *color, void *material, bool value) {
    const uint8_t opacity = color[3];
    if (g_drawsVeil && t_drawing) color[3] = uint8_t(opacity * g_now.Look().smokeVeil);
    g_drawOverAll(self, color, material, value);
    color[3] = opacity;
}
bool OnShowsHiddenParts(void *self) { return (t_drawing && g_now.Look().hiddenParts) || g_showsHiddenParts(self); }

void OnPreHud(void *self, const void *view) {
    g_preHud(self, view);
    if (!t_drawing) return;
    g_beforeHud = false;
    g_shown = looks::Shown::Show;
    painting::Use(nullptr);
    painting::Ask(nullptr);
    if (g_pass == Pass::Hud) return platform::Fill(g_overWhite ? kWhite : kBlack);
    if (!g_main) g_main = g_maybeMain;
    if (!g_main || g_now.place == g_copies.size()) return;
    Copies &to = g_now.To();
    const layers::Scene &scene = *g_now.scene;
    if (GivesDepth()) {
        if (scene.depth) TakeInMiddle(to.depth);
        if (scene.depthWithoutWeapon && !g_weaponSeen) TakeInMiddle(to.depthWithoutWeapon);
    }
    if (g_pass == Pass::World && scene.worldDepth) TakeInMiddle(to.worldDepth);
    if (g_pass != Pass::Players && scene.look.blur) blur::Draw(*g_main, g_frame.width, g_frame.height, g_frame.nearest, g_frame.farthest, scene.look);
    if (g_pass == Pass::Players) return;
    const layers::Base base = g_pass == Pass::Main ? layers::Base::Clean : g_pass == Pass::World ? layers::Base::World : layers::Base::WithoutWeapon;
    if (!g_plan.isBlurred) AddEffects(base, *g_main);
    if (g_pass == Pass::Main && scene.clean) Take(to.clean);
    if (g_pass == Pass::WithoutWeapon) Take(to.withoutWeapon);
    if (g_pass == Pass::World) Take(to.world);
    if (g_plan.isBlurred) AddEffectsToSum(base, base == layers::Base::Clean ? to.clean : base == layers::Base::World ? to.world : to.withoutWeapon);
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
        g_shown = looks::Shown::Show;
        exposure::Set(g_exposure);
        t_drawing = true;
        g_renderView(self, view, hud, clear, what & ~without);
        if (pass == Pass::Players) NextStage(kStages);
        t_drawing = false;
        painting::Use(nullptr);
        painting::Ask(nullptr);
    }
};

class Changed {
public:
    Changed(const Call &call, const looks::Look &look, bool namesOwners)
        : view_(*call.view), veil_(*reinterpret_cast<float *>(static_cast<char *>(call.self) + kVeilPlace)), flags_(view_.flags), usualVeil_(veil_) {
        if (!look.bloom) view_.flags = uint16_t(flags_ & ~kBloomAndToneMapping);
        veil_ *= float(look.smokeVeil);
        owners::NameEverything(namesOwners);
        usual_ = variables::Change(look.variables);
    }
    ~Changed() {
        variables::Change(usual_);
        owners::NameEverything(false);
        veil_ = usualVeil_;
        view_.flags = flags_;
    }
    Changed(const Changed &) = delete;

private:
    View &view_;
    float &veil_;
    const uint16_t flags_;
    const float usualVeil_;
    looks::Variables usual_;
};

bool NeedsOwners(const looks::Look &look) {
    return std::any_of(look.rules.begin(), look.rules.end(), [](const looks::Rule &rule) { return rule.NeedsOwner(); });
}

void DrawPasses(const Call &call) {
    const layers::Scene &scene = *g_now.scene;
    Copies &to = g_now.To();
    if (g_now.drawsMain && g_now.place) {
        call.Draw(Pass::Main, false, scene.usual ? 0 : kDrawHud);
        if (scene.usual) Take(to.usual);
    }
    if (scene.withoutWeapon) {
        call.Draw(Pass::WithoutWeapon, false, kDrawHeldWeapon | (scene.withoutWeaponHud ? 0 : kDrawHud));
        if (scene.withoutWeaponHud) Take(to.withoutWeaponHud);
    }
    if (scene.world) {
        call.Draw(Pass::World, false, scene.worldHud ? 0 : kDrawHud);
        if (scene.worldHud) Take(to.worldHud);
    }
    if (scene.players) {
        const uint16_t flags = call.view->flags;
        call.view->flags = uint16_t(flags & ~kBloomAndToneMapping);
        for (const bool white : {false, true}) call.Draw(Pass::Players, white, kDrawHud);
        call.view->flags = flags;
    }
    if (scene.hud)
        for (const bool white : {false, true}) {
            call.Draw(Pass::Hud, white, 0);
            Take(to.hud[white]);
        }
}

void DrawScenes(const Call &call) {
    if (std::any_of(g_plan.scenes.begin(), g_plan.scenes.end(), [](const layers::Scene &scene) { return NeedsOwners(scene.look); })) owners::Learn();
    for (size_t i = 0; i < g_plan.scenes.size(); i++) {
        const layers::Scene &scene = g_plan.scenes[i];
        Begin(scene, i, g_plan.DrawsMain(scene) || !i);
        const Changed changed(call, scene.look, NeedsOwners(scene.look));
        DrawPasses(call);
    }
}

void Answer(const Call &call) {
    const passes::Question asked = *std::exchange(g_question, std::nullopt);
    layers::Scene scene;
    scene.look = asked.look;
    auto pixel = [](double percent, int size) { return std::clamp(int(percent * size / 100), 0, size - 1); };
    const painting::Question question{pixel(asked.across, g_frame.width), pixel(asked.down, g_frame.height), *g_main, [](float depth) {
        static float before = -1;
        if (g_hits.empty()) before = -1;
        if (!g_material || g_material->part == materials::Part::None) return;
        const bool isSolid = depth != std::exchange(before, depth);
        if (isSolid) g_hits.clear();
        if (g_shown == looks::Shown::Cover) return;
        const owners::Owner owner = OwnerNow();
        const passes::Hit hit{g_material->part, g_material->name, g_material->group, g_material->shader, owner.model, owner.player};
        const bool isKnown = !g_hits.empty() && g_hits[0].material == hit.material && g_hits[0].player == hit.player;
        if (!isKnown) g_hits.insert(g_hits.begin(), hit);
    }};
    g_hits.clear();
    g_version++;
    owners::Learn();
    Begin(scene, g_plan.scenes.size(), true);
    {
        const Changed changed(call, scene.look, true);
        painting::Ask(&question);
        call.Draw(asked.world ? Pass::World : Pass::Main, false, kDrawHud);
    }
    asked.answer(g_hits);
}

bool ReadCopies() {
    auto both = [](auto (&copies)[2], cutout::Both &into) { return copies[0].Read(into.black) && copies[1].Read(into.white); };
    g_frame.scenes.resize(g_plan.scenes.size());
    for (size_t i = 0; i < g_plan.scenes.size(); i++) {
        const layers::Scene &s = g_plan.scenes[i];
        Copies &from = g_copies[i];
        passes::Pictures &to = g_frame.scenes[i];
        const bool read = (!s.usual || from.usual.Read(to.usual)) && (!s.clean || from.clean.Read(to.clean)) && (!s.depth || from.depth.Read(to.depth)) &&
                          (!s.depthWithoutWeapon || from.depthWithoutWeapon.Read(to.depthWithoutWeapon)) &&
                          (!s.withoutWeapon || from.withoutWeapon.Read(to.withoutWeapon)) &&
                          (!s.withoutWeaponHud || from.withoutWeaponHud.Read(to.withoutWeaponHud)) && (!s.world || from.world.Read(to.world)) &&
                          (!s.worldHud || from.worldHud.Read(to.worldHud)) && (!s.worldDepth || from.worldDepth.Read(to.worldDepth)) &&
                          (!s.players || (both(from.stages[kPlayers], to.figures.players) && both(from.stages[kEffects], to.figures.effects) &&
                                          both(from.stages[kWeapon], to.figures.weapon))) &&
                          (!g_plan.isBlurred || !s.playersInMiddle ||
                           (both(from.stagesInMiddle[kPlayers], to.figuresInMiddle.players) && both(from.stagesInMiddle[kEffects], to.figuresInMiddle.effects) &&
                            both(from.stagesInMiddle[kWeapon], to.figuresInMiddle.weapon))) &&
                          (!s.hud || both(from.hud, to.hud));
        if (!read) return false;
        to.made.resize(s.made.size());
        for (size_t one = 0; one < s.made.size(); one++)
            if (one >= from.made.size() || !from.made[one].Read(to.made[one])) return false;
    }
    return true;
}

void OnRenderView(void *self, View *view, const void *hud, int clear, int what) {
    const engine::Demo demo = engine::GetDemo();
    g_hasDrawn = false;
    if (!g_plan.isBlurred) g_hasFrame = false;
    if (!g_wanted || !(what & kDrawHud) || !demo.playing || !demo.inGame) return g_renderView(self, view, hud, clear, what);
    const Call call{self, view, hud, clear, what};
    g_view = self;
    g_frame.width = view->width, g_frame.height = view->height;
    g_frame.nearest = view->nearest, g_frame.farthest = view->farthest;
    g_main.reset();
    g_maybeMain.reset();
    if (g_copies.size() < g_plan.scenes.size()) g_copies.resize(g_plan.scenes.size());
    effectdrawing::NextPicture(g_uses);
    platform::HoldHudClock(true);
    Begin(g_plan.scenes[0], 0, true);
    g_exposure = exposure::Get();
    call.Draw(Pass::Main, false, 0);
    if (g_main) {
        static Copy usual;
        usual.Take(*g_main, g_frame.width, g_frame.height, false);
        if (g_plan.scenes[0].usual) Take(g_copies[0].usual);
        engine::StopFrameTime(true);
        const bool drawsMore = g_plan.Passes() || g_question;
        const exposure::State next = exposure::Get();
        const looks::Variables usualMeasuring = variables::Change({{"mat_dynamic_tonemapping", 0}});
        DrawScenes(call);
        if (g_question) Answer(call);
        variables::Change(usualMeasuring);
        exposure::Set(next);
        engine::StopFrameTime(false);
        if (drawsMore) usual.PutBack(*g_main);
        g_hasDrawn = true;
        if (!g_plan.isBlurred || g_part.IsLast()) {
            g_hasFrame = ReadCopies();
            g_frame.plan = g_plan;
            g_frame.number++;
        }
        if (const cutout::Bgra *picture = g_instead ? g_instead() : nullptr)
            framebuffer::Show(*picture, g_frame.width, g_frame.height, *g_main, g_frame.width, g_frame.height);
    }
    platform::HoldHudClock(false);
}

}

namespace passes {

bool Hook() {
    static bool tried = false, hooked = false;
    if (std::exchange(tried, true)) return hooked;
    void **view = platform::FindClassTable("client", "13CCSViewRender", 0), **context = platform::FindClassTable("materialsystem", "17CMatRenderContext", 0);
    auto engineFactory = platform::FindFactory("engine");
    void *overAll = engineFactory ? engineFactory("VEngineRenderView014", nullptr) : nullptr;
    if (!view || !context || !overAll || !exposure::Find(view[kRenderView]) || !engine::StopFrameTime(true)) return false;
    engine::StopFrameTime(false);
    return hooked = platform::WatchDrawing({BeforeDrawing, AfterDrawing, OnTarget, OnClear}) && platform::Replace(context + kBind, OnBind, g_bind) &&
                    platform::Replace(context + kDepthRange, OnDepthRange, g_depthRange) && platform::Replace(view + kPreHud, OnPreHud, g_preHud) &&
                    platform::Replace(view + kDrawVeil, OnDrawVeil, g_drawVeil) &&
                    platform::Replace(view + kShowsHiddenParts, OnShowsHiddenParts, g_showsHiddenParts) &&
                    platform::Replace(*static_cast<void ***>(overAll) + kDrawOverAll, OnDrawOverAll, g_drawOverAll) &&
                    platform::Replace(view + kRenderView, OnRenderView, g_renderView);
}

bool AllowRules(const looks::Rules &rules, std::string &error) {
    for (const looks::Rule &rule : rules) {
        if (rule.NeedsOwner() && !owners::Hook()) return error = "rules for players, teams and models are not available in this game version", false;
        if (rule.ChangesColors() && !painting::Hook()) return error = "rules with colors are not available in this game version", false;
    }
    return true;
}

bool HasMaterial(const std::string &name) { return FindMaterial(name); }

void Want(const layers::Plan &plan) {
    g_wanted = true;
    if (g_plan.Has(plan) && plan.Has(g_plan)) return;
    g_plan = plan;
    g_hasFrame = false;
    g_uses = UsesOf(plan);
    g_version++;
    painting::Rest();
}
void Stop() {
    if (std::exchange(g_wanted, false)) painting::Rest(), effectdrawing::Rest();
    g_hasFrame = g_hasDrawn = false;
    g_question.reset();
}
bool Ask(const Question &question) {
    if (!owners::Hook() || !painting::Hook()) return false;
    g_question = question;
    return true;
}
void TakePart(const shutter::Part &part) { g_part = part; }
bool HasDrawn(const layers::Plan &needed) { return g_hasDrawn && g_plan.Has(needed); }
const Frame *Latest(const layers::Plan &needed) { return g_hasFrame && g_frame.plan.Has(needed) ? &g_frame : nullptr; }
void ShowInstead(const cutout::Bgra *(*picture)()) { g_instead = picture; }

}
