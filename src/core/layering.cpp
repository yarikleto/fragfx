#include "layering.h"
#include "console.h"
#include "effectdrawing.h"
#include "engine.h"
#include "framebuffer.h"
#include "layereffects.h"
#include "layerpictures.h"
#include "passes.h"
#include "recorder.h"
#include "text.h"
#include "variables.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <optional>
#include <utility>

namespace {

constexpr const char *kUsage = "Usage: afx_layer add <kind> [name]\n       afx_layer remove <name>|all\n       afx_layer list\n"
                               "       afx_layer move <name> <place>\n       afx_layer show <name>|all|none\n"
                               "       afx_layer set <name> <setting> <value>\n"
                               "       afx_layer rule add <name> <option>=<value> ...\n"
                               "       afx_layer rule edit <name> <number> <option>=<value> ...\n"
                               "       afx_layer rule move <name> <number> <number>\n       afx_layer rule remove <name> <number>\n"
                               "       afx_layer rule list|clear <name>\n       afx_layer pick [<x> <y>]\n"
                               "       afx_layer effect <layer> list\n       afx_layer effect <layer> <effect> on|off\n"
                               "       afx_layer effect <layer> <effect> <setting> <value>|default\n       afx_layer effect <layer> save <file>\n"
                               "       afx_layer effect folder add|remove <folder>";
constexpr int kMostTicksForPick = 120;
constexpr const char *kUnsupported = "layers are not available in this game version.";
constexpr const char *kAll = "all", *kNone = "none", *kQueue = "mat_queue_mode";

layers::List g_layers;
std::string g_shown = kNone;
int g_ticksForPick = 0;
layering::Picked g_picked;
std::atomic<bool> g_waitsForClick{false};
bool g_answersClick = false;
std::atomic<void *> g_window{nullptr};
std::pair<const char *, std::string> g_hints[] = {{"SDL_MOUSE_FOCUS_CLICKTHROUGH", "0"}, {"SDL_MAC_MOUSE_FOCUS_CLICKTHROUGH", "0"}};
std::string g_title;
bool g_heldButton = false, g_heldEscape = false;

template <typename Function> Function Sdl(const char *name) { return reinterpret_cast<Function>(dlsym(RTLD_DEFAULT, name)); }

std::string SetTitle(const std::string &title) {
    static const auto get = Sdl<const char *(*)(void *)>("SDL_GetWindowTitle");
    static const auto set = Sdl<void (*)(void *, const char *)>("SDL_SetWindowTitle");
    if (!get || !set || !g_window) return "";
    const std::string old = get(g_window);
    set(g_window, title.c_str());
    return old;
}

void EndWait() {
    if (!g_waitsForClick.exchange(false)) return;
    SetTitle(g_title);
    if (const auto setHint = Sdl<int (*)(const char *, const char *)>("SDL_SetHint"))
        for (const auto &[name, value] : g_hints) setHint(name, value.c_str());
}

bool HoldsMouse() {
    using Clock = std::chrono::steady_clock;
    static std::optional<Clock::time_point> since;
    if (!engine::HasInput()) return since.reset(), false;
    if (!since) since = Clock::now();
    return Clock::now() - *since > std::chrono::milliseconds(300);
}

void PickAt(int x, int y) {
    static const auto windowSize = Sdl<void (*)(void *, int *, int *)>("SDL_GetWindowSize");
    int width = 0, height = 0;
    if (windowSize && g_window) windowSize(g_window, &width, &height);
    const bool pointed = !HoldsMouse() && width > 0 && height > 0;
    std::string error;
    EndWait();
    g_answersClick = layering::Pick(pointed ? std::clamp((x + 0.5) / width, 0.0, 1.0) * 100 : 50, pointed ? std::clamp((y + 0.5) / height, 0.0, 1.0) * 100 : 50, error);
    if (!g_answersClick) console::Print("afx_layer pick: %s\n", error.c_str());
}

effects::Moment MomentNow() {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    static Clock::time_point before = start;
    static unsigned long long pictures = 0;
    const Clock::time_point now = Clock::now();
    const double step = std::chrono::duration<double>(now - std::exchange(before, now)).count();
    pictures++;
    if (recorder::IsRecording()) return {recorder::Pictures(), recorder::Seconds(), recorder::PictureSeconds(), !recorder::Pictures(), true};
    return {pictures, std::chrono::duration<double>(now - start).count(), std::min(step, 0.25), false, false};
}

layers::List Visible() {
    if (g_shown == kAll) return g_layers;
    const layers::Layer *one = layers::Find(g_layers, g_shown);
    return one ? layers::List{*one} : layers::List{};
}

const cutout::Bgra *Instead() {
    const layers::List visible = Visible();
    const passes::Frame *frame = visible.empty() || !recorder::IsIdle() ? nullptr : passes::Latest(layers::MakePlan(visible));
    return frame ? &layerpictures::ForWindow(visible, *frame) : nullptr;
}

void DrawOnMainThread(bool on) {
    static bool isOn = false;
    std::string users;
    if (on == isOn || !engine::GetCvar(kQueue, users) || !engine::OverrideCvar(kQueue, on ? 0 : atoi(users.c_str()))) return;
    isOn = on;
}

void PrintList() {
    if (g_layers.empty()) console::Print("There are no layers.\n");
    for (size_t i = 0; i < g_layers.size(); i++) {
        const layers::Layer &layer = g_layers[i];
        std::string line = std::to_string(i + 1) + ": " + layer.name + (layer.name == layers::KindName(layer.kind) ? "" : std::string(" (") + layers::KindName(layer.kind) + ")");
        layers::Layer usual{};
        usual.kind = layer.kind;
        for (const std::string &setting : layers::SettingsOf(layer.kind)) {
            const std::string value = layers::Value(layer, setting);
            if (!layers::IsForLooks(setting) || value != layers::Value(usual, setting)) line += ", " + setting + " " + value;
        }
        if (const size_t rules = layer.look.rules.size()) line += ", " + std::to_string(rules) + (rules == 1 ? " rule" : " rules");
        console::Print("%s\n", line.c_str());
    }
    const int drawings = layers::Drawings(g_layers);
    if (drawings > 1) console::Print("While recording, the game draws each picture %d times.\n", drawings);
    if (g_shown != kNone) console::Print("Shown in the window: %s\n", g_shown.c_str());
}

std::string PrintRules(const std::string &name) {
    const layers::Layer *layer = layers::Find(g_layers, name);
    if (!layer) {
        std::string error;
        layers::List ignored = g_layers;
        layers::Edit(ignored, {"remove", name}, error);
        return error + ".";
    }
    const looks::Rules &rules = layer->look.rules;
    if (rules.empty()) console::Print("The layer %s has no rules.\n", layer->name.c_str());
    for (size_t i = 0; i < rules.size(); i++) console::Print("%zu: %s\n", i + 1, looks::Write(rules[i]).c_str());
    return "";
}

bool IsInUse(const std::string &material) {
    return std::any_of(g_layers.begin(), g_layers.end(), [&](const layers::Layer &layer) {
        return std::any_of(layer.look.rules.begin(), layer.look.rules.end(), [&](const looks::Rule &rule) { return rule.swap == material; });
    });
}

void OnPicked(const std::vector<passes::Hit> &hits) {
    g_ticksForPick = 0;
    g_answersClick = false;
    g_picked.id++, g_picked.hits = hits;
    if (hits.empty()) return console::Print("afx_layer pick: nothing is drawn here.\n");
    console::Print("From front to back:\n");
    const std::vector<engine::Player> players = engine::GetPlayers();
    for (const passes::Hit &hit : hits) {
        std::string line = "  part=" + materials::PartNames()[size_t(hit.part)];
        for (const engine::Player &player : players)
            if (player.place == hit.player) line += " player=#" + std::to_string(player.userId) + " (" + player.name + ")";
        line += " material=" + hit.material + " group=\"" + hit.group + "\" shader=" + hit.shader;
        if (!hit.model.empty()) line += " model=" + hit.model;
        console::Print("%s\n", line.c_str());
    }
}

std::string PickCommand(const std::vector<std::string> &words) {
    double across = 50, down = 50;
    std::string error;
    if (words.size() == 3 && (!text::ReadNumber(words[1], across) || !text::ReadNumber(words[2], down))) return kUsage;
    if (words.size() != 1 && words.size() != 3) return kUsage;
    layering::Pick(across, down, error);
    return error;
}

}

namespace layering {

const layers::List &Now() { return g_layers; }
const std::string &Shown() { return g_shown; }

bool Set(const layers::List &list, std::string &error, From from) {
    if (!list.empty() && !passes::Hook()) return error = kUnsupported, false;
    for (const layers::Layer &layer : list) {
        if (!outputs::Fits(layer, recorder::FormatsNow(), error)) return error += ".", false;
        if (!passes::AllowRules(layer.look.rules, error) || !variables::Exist(layer.look.variables, error)) return error += ".", false;
        for (const looks::Rule &rule : layer.look.rules)
            if (from == From::User && !rule.swap.empty() && !IsInUse(rule.swap) && !passes::HasMaterial(rule.swap)) return error = "the game has no material " + rule.swap + ".", false;
    }
    if (!layereffects::Allow(g_layers, list, from == From::User, error)) return error += ".", false;
    effectdrawing::UseClock(MomentNow);
    g_layers = list;
    if (g_shown != kNone && Visible().empty()) g_shown = kNone;
    return true;
}

bool Show(const std::string &name, std::string &error) {
    if (name != kNone) {
        const engine::Demo demo = engine::GetDemo();
        if (g_layers.empty()) return error = "there are no layers. Add one with afx_layer add <kind>.", false;
        if (!demo.playing || !demo.inGame) return error = "play a demo first.", false;
        layers::List ignored = g_layers;
        if (name != kAll && !layers::Find(g_layers, name)) return layers::Edit(ignored, {"remove", name}, error), error += ".", false;
    }
    g_shown = name;
    return true;
}

bool Pick(double across, double down, std::string &error) {
    const engine::Demo demo = engine::GetDemo();
    if (across < 0 || across > 100 || down < 0 || down > 100) return error = "the place must be in percent, from 0 to 100, from the left and from the top.", false;
    if (!demo.playing || !demo.inGame) return error = "play a demo first.", false;
    if (!recorder::IsIdle()) return error = "wait until the recording is done.", false;
    const layers::List visible = Visible();
    passes::Question question{{}, false, across, down, OnPicked};
    if (visible.size() == 1) {
        question.look = visible[0].look;
        question.world = visible[0].kind == layers::Kind::World || visible[0].kind == layers::Kind::WorldDepth;
    }
    if (!passes::Hook() || !passes::Ask(question)) return error = "picking is not available in this game version.", false;
    g_ticksForPick = kMostTicksForPick;
    return true;
}
const Picked &LastPicked() { return g_picked; }

bool WaitForClick(bool on, std::string &error) {
    if (!on) return EndWait(), true;
    const engine::Demo demo = engine::GetDemo();
    if (!demo.playing || !demo.inGame) return error = "play a demo first.", false;
    if (!recorder::IsIdle()) return error = "wait until the recording is done.", false;
    if (!passes::Hook()) return error = "picking is not available in this game version.", false;
    if (g_waitsForClick.exchange(true)) return true;
    g_title = SetTitle("Click what you want to pick. Esc stops.");
    const auto hint = Sdl<const char *(*)(const char *)>("SDL_GetHint");
    const auto setHint = Sdl<int (*)(const char *, const char *)>("SDL_SetHint");
    for (auto &[name, value] : g_hints) {
        if (!hint || !setHint) break;
        const char *before = hint(name);
        value = before ? before : "0";
        setHint(name, "1");
    }
    return true;
}
bool WaitsForClick() { return g_waitsForClick || g_answersClick; }

bool OnEvent(const void *sdlEvent) {
    auto *event = static_cast<const unsigned char *>(sdlEvent);
    auto number = [&](int offset) { int32_t v; memcpy(&v, event + offset, sizeof v); return v; };
    constexpr int kEscape = 41;
    switch (uint32_t(number(0))) {
    case 0x300:
        if (number(16) != kEscape) return false;
        if (!g_waitsForClick) return g_heldEscape;
        EndWait();
        return g_heldEscape = true;
    case 0x301: return number(16) == kEscape && std::exchange(g_heldEscape, false);
    case 0x401:
        if (!g_waitsForClick) return false;
        PickAt(number(20), number(24));
        return g_heldButton = true;
    case 0x402: return std::exchange(g_heldButton, false);
    }
    return false;
}

void OnTick() {
    if (g_shown != kNone && !engine::GetDemo().playing) g_shown = kNone;
    if (g_waitsForClick && (!engine::GetDemo().playing || !recorder::IsIdle())) EndWait();
    layers::List drawn = Visible();
    const layers::List &recorded = recorder::Layers();
    if (g_ticksForPick && !--g_ticksForPick) {
        g_answersClick = false;
        console::Print("afx_layer pick: the game did not draw a picture.\n");
    }
    if (drawn.empty() && recorded.empty() && !g_ticksForPick && !recorder::IsBlurred()) {
        passes::Stop();
        return DrawOnMainThread(false);
    }
    DrawOnMainThread(true);
    if (recorder::IsStarted()) drawn.insert(drawn.end(), recorded.begin(), recorded.end());
    if (drawn.empty() && !g_ticksForPick) return passes::Stop();
    passes::ShowInstead(Instead);
    passes::Want(layers::MakePlan(drawn, recorder::IsStarted() && recorder::IsBlurred()));
}

void OnFrame(void *window) {
    g_window = window;
    static const auto drawableSize = Sdl<void (*)(void *, int *, int *)>("SDL_GL_GetDrawableSize");
    int width = 0, height = 0;
    if (drawableSize) drawableSize(window, &width, &height);
    if (g_waitsForClick && width > 0 && height > 0) framebuffer::ShowPicking(width, height, HoldsMouse());
    if (g_shown == kNone || recorder::IsIdle()) return;
    const layers::List visible = Visible();
    const passes::Frame *frame = passes::Latest(layers::MakePlan(visible, recorder::IsStarted() && recorder::IsBlurred()));
    if (!frame || visible.empty()) return;
    if (width > 0 && height > 0) framebuffer::Show(layerpictures::ForWindow(visible, *frame), frame->width, frame->height, 0, width, height);
}

std::string Command(const sdk::CCommand &args) {
    std::vector<std::string> words = text::Words(args.AllArgs());
    std::string error;
    if (words.empty() || (words.size() == 1 && words[0] == "list")) return PrintList(), "";
    if (words[0] == "show") {
        if (words.size() != 2) return kUsage;
        Show(words[1], error);
        return error;
    }
    if (words[0] == "pick") return PickCommand(words);
    if (words[0] == "rule" && words.size() == 3 && words[1] == "list") return PrintRules(words[2]);
    layers::List changed = g_layers;
    if (words[0] == "effect") {
        if (!layereffects::Command(changed, words, error)) return error.empty() ? kUsage : error + ".";
        Set(changed, error);
        return error;
    }
    const bool givesPreset = words.size() == 4 && words[0] == "set" && words[2] == "effects" && words[3] != "off";
    if (givesPreset) words[3] = recorder::ResolvePath(words[3]);
    if (!layers::Edit(changed, words, error)) return error.empty() ? kUsage : error + ".";
    if (Set(changed, error) && givesPreset) layereffects::PrintProblems(*layers::Find(g_layers, words[1]));
    return error;
}

}
