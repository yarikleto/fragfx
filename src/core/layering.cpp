#include "layering.h"
#include "console.h"
#include "engine.h"
#include "framebuffer.h"
#include "layerpictures.h"
#include "passes.h"
#include "recorder.h"
#include "text.h"
#include <cstdlib>
#include <dlfcn.h>
#include <utility>

namespace {

constexpr const char *kUsage = "Usage: afx_layer add <kind> [name]\n       afx_layer remove <name>|all\n       afx_layer list\n"
                               "       afx_layer move <name> <place>\n       afx_layer show <name>|all|none\n"
                               "       afx_layer set <name> <setting> <value>";
constexpr const char *kUnsupported = "layers are not available in this game version.";
constexpr const char *kAll = "all", *kNone = "none", *kQueue = "mat_queue_mode";

layers::List g_layers;
std::string g_shown = kNone;
int g_version = 0;

layers::List Visible() {
    if (g_shown == kAll) return g_layers;
    const layers::Layer *one = layers::Find(g_layers, g_shown);
    return one ? layers::List{*one} : layers::List{};
}

// While a recording runs, the window gets the layer later, so that the usual video has the usual picture.
const cutout::Bgra *Instead(const passes::Frame &frame) {
    const layers::List visible = Visible();
    return visible.empty() || !recorder::IsIdle() ? nullptr : &layerpictures::ForWindow(visible, frame);
}

// With a thread of its own the game would still draw one pass while the next one is prepared.
void DrawOnMainThread(bool on) {
    static bool isOn = false;
    std::string users;
    if (on == isOn || !engine::GetCvar(kQueue, users) || !engine::OverrideCvar(kQueue, on ? 0 : atoi(users.c_str()))) return;
    isOn = on;
}

bool WantsHudOfUsual(const layers::List &list) {
    for (const layers::Layer &layer : list)
        if (layer.kind == layers::Kind::Clean && layer.hud && layer.weapon) return true;
    return false;
}

void PrintList() {
    if (g_layers.empty()) console::Print("There are no layers.\n");
    for (size_t i = 0; i < g_layers.size(); i++) {
        const layers::Layer &layer = g_layers[i];
        std::string line = std::to_string(i + 1) + ": " + layer.name + (layer.name == layers::KindName(layer.kind) ? "" : std::string(" (") + layers::KindName(layer.kind) + ")");
        for (const std::string &setting : layers::SettingsOf(layer.kind)) line += ", " + setting + " " + layers::Value(layer, setting);
        console::Print("%s\n", line.c_str());
    }
    const int passes = layers::MakePlan(g_layers).Passes();
    if (passes) console::Print("The game draws each picture %d times.\n", passes + 1);
    if (g_shown != kNone) console::Print("Shown in the window: %s\n", g_shown.c_str());
}

} // namespace

namespace layering {

const layers::List &Now() { return g_layers; }
int Version() { return g_version; }
const std::string &Shown() { return g_shown; }

bool Set(const layers::List &list, std::string &error) {
    if (!list.empty() && !passes::Hook()) return error = kUnsupported, false;
    g_layers = list;
    g_version++;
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
    g_version++;
    return true;
}

void OnTick() {
    if (g_shown != kNone && !engine::GetDemo().playing) g_shown = kNone, g_version++;
    layers::List drawn = Visible();
    const layers::List &recorded = recorder::Layers();
    if (drawn.empty() && recorded.empty()) {
        passes::Stop();
        return DrawOnMainThread(false);
    }
    DrawOnMainThread(true);
    // The frames before a recording are not drawn several times, because the clip begins at a certain moment.
    if (recorder::IsStarted()) drawn.insert(drawn.end(), recorded.begin(), recorded.end());
    if (drawn.empty()) return passes::Stop();
    passes::ShowInstead(Instead);
    passes::Want(layers::MakePlan(drawn), WantsHudOfUsual(drawn));
}

void OnFrame(void *window) {
    if (g_shown == kNone || recorder::IsIdle()) return;
    const passes::Frame *frame = passes::Latest();
    const layers::List visible = Visible();
    if (!frame || visible.empty()) return;
    static const auto drawableSize = reinterpret_cast<void (*)(void *, int *, int *)>(dlsym(RTLD_DEFAULT, "SDL_GL_GetDrawableSize"));
    int width = 0, height = 0;
    if (drawableSize) drawableSize(window, &width, &height);
    if (width > 0 && height > 0) framebuffer::Show(layerpictures::ForWindow(visible, *frame), frame->width, frame->height, 0, width, height);
}

std::string Command(const sdk::CCommand &args) {
    const std::vector<std::string> words = text::Words(args.AllArgs());
    std::string error;
    if (words.empty() || (words.size() == 1 && words[0] == "list")) return PrintList(), "";
    if (words[0] == "show") {
        if (words.size() != 2) return kUsage;
        Show(words[1], error);
        return error;
    }
    layers::List changed = g_layers;
    if (!layers::Edit(changed, words, error)) return error.empty() ? kUsage : error + ".";
    Set(changed, error);
    return error;
}

} // namespace layering
