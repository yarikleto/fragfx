#include "camera.h"
#include "console.h"
#include "control.h"
#include "engine.h"
#include "playback.h"
#include "recorder.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <utility>

namespace {

using campath::View;

enum class Mode { Off, Free, Path };
Mode g_mode = Mode::Off;
bool g_available = false;
View g_view;     // what the camera shows, or the game's own view while it is off
int g_oldMode = 0; // the spectator mode to return to
int g_notPlaying = 0;
std::vector<campath::Point> g_edited, g_played; // the user's path; the path of a job
bool g_followEdited = false;
int g_version = 0;
double g_speed = 400; // units per second
std::chrono::steady_clock::time_point g_lastFrame;

// SDL scancodes. Everything else still reaches the game, so the console key and key bindings keep working.
enum Key { kA = 4, kC = 6, kD = 7, kE = 8, kF = 9, kQ = 20, kR = 21, kS = 22, kW = 26, kSpace = 44, kShift = 225 };
constexpr int kKeys[] = {kA, kC, kD, kE, kF, kQ, kR, kS, kW, kSpace, kShift};
enum ActionKey { kK = 14, kL = 15, kV = 25, kReturn = 40 };
bool g_held[256]; // camera keys that are down and were kept from the game
bool g_heldButton[8];

constexpr double kFastFactor = 4, kRollPerSecond = 45, kZoomPerSecond = 40, kMaxPitch = 89;
constexpr double kMinSpeed = 10, kMaxSpeed = 5000;

double Clamp(double v, double low, double high) { return std::max(low, std::min(high, v)); }

void EnterMode(Mode mode) {
    if (g_mode == Mode::Off) {
        g_oldMode = engine::GetSpectatorMode();
        g_lastFrame = std::chrono::steady_clock::now();
    }
    g_notPlaying = 0;
    g_mode = mode;
}

void Fly() {
    auto now = std::chrono::steady_clock::now();
    double seconds = std::min(0.1, std::chrono::duration<double>(now - g_lastFrame).count());
    g_lastFrame = now;
    if (double movie = recorder::FrameSeconds()) seconds = movie; // even movement in the video, however slow it renders
    if (!engine::HasInput()) return;

    auto pressed = [](int plus, int minus) { return double(g_held[plus]) - double(g_held[minus]); };
    double step = g_speed * (g_held[kShift] ? kFastFactor : 1) * seconds;
    double pitch = g_view.angles[0] * M_PI / 180, yaw = g_view.angles[1] * M_PI / 180;
    double ahead = pressed(kW, kS), right = pressed(kD, kA), up = pressed(kSpace, kC);
    double move[3] = {ahead * std::cos(pitch) * std::cos(yaw) + right * std::sin(yaw),
                      ahead * std::cos(pitch) * std::sin(yaw) - right * std::cos(yaw), up - ahead * std::sin(pitch)};
    double length = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
    for (int i = 0; i < 3 && length > 0.01; i++) g_view.position[i] += move[i] / length * step;
    g_view.angles[2] = std::remainder(g_view.angles[2] + pressed(kE, kQ) * kRollPerSecond * seconds, 360);
    g_view.fov = Clamp(g_view.fov + pressed(kF, kR) * kZoomPerSecond * seconds, campath::kMinFov, campath::kMaxFov);
}

bool OnView(float *position, float *angles, float *fov) {
    if (fov) { // the picture; the same view is then used for the sound
        if (g_mode == Mode::Free) Fly();
        if (g_mode == Mode::Path) g_view = campath::Evaluate(g_followEdited ? g_edited : g_played, engine::GetExactTick());
        if (g_mode == Mode::Off) {
            for (int i = 0; i < 3; i++) g_view.position[i] = position[i], g_view.angles[i] = angles[i];
            g_view.fov = *fov;
        }
    }
    if (g_mode == Mode::Off) return false;
    for (int i = 0; i < 3; i++) position[i] = float(g_view.position[i]), angles[i] = float(g_view.angles[i]);
    if (fov) *fov = float(g_view.fov);
    return true;
}

void Turn(int x, int y) {
    std::string text;
    double sensitivity = engine::GetCvar("sensitivity", text) ? atof(text.c_str()) : 0;
    double degrees = 0.022 * (sensitivity > 0 ? sensitivity : 2.5) * std::min(1.0, g_view.fov / 90);
    g_view.angles[0] = Clamp(g_view.angles[0] + y * degrees, -kMaxPitch, kMaxPitch);
    g_view.angles[1] = std::remainder(g_view.angles[1] - x * degrees, 360);
}

std::string Describe(const View &v) {
    char text[160];
    snprintf(text, sizeof text, "position %.1f %.1f %.1f  angles %.1f %.1f %.1f  fov %.1f", v.position[0], v.position[1],
             v.position[2], v.angles[0], v.angles[1], v.angles[2], v.fov);
    return text;
}

bool ParseNumber(const char *text, double &value) {
    char *end = nullptr;
    value = strtod(text, &end);
    return *text && !*end && std::isfinite(value);
}

bool DemoIsPlaying() {
    engine::Demo demo = engine::GetDemo();
    return demo.playing && demo.inGame;
}

std::string PathFile(const std::string &name) {
    std::string file = recorder::ResolvePath(name);
    return file.size() > 5 && !file.compare(file.size() - 5, 5, ".json") ? file : file + ".json";
}

void PathChanged() {
    g_version++;
    if (g_mode == Mode::Path && g_followEdited && g_edited.size() < campath::kMinPoints) EnterMode(Mode::Free);
}

void AddPoint() {
    campath::Point point{engine::GetDemo().tick, g_view};
    for (double &angle : point.view.angles) angle = std::remainder(angle, 360);
    point.view.fov = Clamp(point.view.fov, campath::kMinFov, campath::kMaxFov);
    auto at = std::lower_bound(g_edited.begin(), g_edited.end(), point.tick,
                               [](const campath::Point &p, int tick) { return p.tick < tick; });
    bool replace = at != g_edited.end() && at->tick == point.tick;
    if (replace) *at = point;
    else at = g_edited.insert(at, point);
    PathChanged();
    console::Print("afx_path: %s point %d at tick %d\n", replace ? "replaced" : "added", int(at - g_edited.begin()) + 1, point.tick);
}

std::string FollowEdited() {
    if (!g_available) return "the camera is not available in this game version.";
    if (!DemoIsPlaying()) return "play a demo first.";
    std::string error = campath::Check(g_edited);
    if (!error.empty()) return error + ".";
    g_followEdited = true;
    EnterMode(Mode::Path);
    return "";
}

bool Act(int key) {
    switch (key) {
    case kK: return AddPoint(), true;
    case kL:
        if (g_mode == Mode::Path) return camera::StopPath(), true;
        if (std::string problem = camera::PlayPath(); !problem.empty()) console::Print("afx_path: %s\n", problem.c_str());
        return true;
    case kReturn: return engine::Exec("demo_togglepause"), true;
    case kV: return control::RecordKey();
    }
    return false;
}

std::string Save(const std::string &name) {
    std::string error = campath::Check(g_edited), file = PathFile(name);
    struct stat st;
    if (error.empty() && !stat(file.c_str(), &st)) error = file + " already exists";
    if (error.empty()) {
        std::ofstream out(file);
        out << campath::ToJson(g_edited);
        out.close();
        if (!out) error = "cannot write " + file;
    }
    if (error.empty()) console::Print("afx_path: saved %s (%d points)\n", file.c_str(), int(g_edited.size()));
    return error;
}

std::string Load(const std::string &name) {
    std::string file = PathFile(name), error;
    std::ifstream in(file);
    if (!in) return "cannot read " + file;
    std::ostringstream text;
    text << in.rdbuf();
    if (!campath::FromJson(text.str(), g_edited, error)) return file + ": " + error;
    PathChanged();
    console::Print("afx_path: loaded %s (%d points)\n", file.c_str(), int(g_edited.size()));
    return "";
}

} // namespace

namespace camera {

bool Init() { return g_available = engine::HookView(OnView); }

void OnTick() {
    if (g_mode == Mode::Off) return;
    engine::Demo demo = engine::GetDemo();
    // Jumping back in a demo loads it again, so only a longer absence means that it was closed.
    g_notPlaying = demo.playing ? 0 : g_notPlaying + 1;
    if (g_notPlaying > 300) return Off();
    // Chase mode is the one in which the watched player has a body. The game changes it by itself, for example
    // when that player dies. Commands run in the next pass, so do not repeat them in every one.
    static int pause = 0;
    if (demo.inGame && --pause <= 0 && engine::GetSpectatorMode() != engine::kChase) {
        engine::Exec("spec_mode " + std::to_string(engine::kChase));
        pause = 5;
    }
}

bool OnEvent(const void *sdlEvent) {
    auto *event = static_cast<const unsigned char *>(sdlEvent);
    auto number = [&](int offset) { int32_t v; memcpy(&v, event + offset, sizeof v); return v; };
    const uint32_t type = uint32_t(number(0));
    const bool flying = g_mode == Mode::Free && engine::HasInput();
    switch (type) {
    case 0x300: case 0x301: { // key down, key up
        const int key = number(16);
        if (key == kK || key == kL || key == kV || key == kReturn) {
            if (type == 0x301) return std::exchange(g_held[key], false);
            if (event[13]) return g_held[key];
            const bool ours = flying || (g_mode == Mode::Path && g_followEdited && engine::HasInput());
            return ours && (g_held[key] = Act(key));
        }
        if (std::find(std::begin(kKeys), std::end(kKeys), key) == std::end(kKeys)) return false;
        // A release goes to whoever got the press.
        if (type == 0x301) return std::exchange(g_held[key], false);
        return flying && (g_held[key] = true);
    }
    case 0x400: // mouse moved
        if (flying) Turn(number(28), number(32));
        return flying;
    case 0x401: case 0x402: { // mouse button down, up: they would change the watched player
        bool &held = g_heldButton[event[16] & 7];
        if (type == 0x402) return std::exchange(held, false);
        return flying && (held = true);
    }
    case 0x403: // wheel
        if (flying) g_speed = Clamp(g_speed * std::pow(1.15, Clamp(number(20), -5, 5)), kMinSpeed, kMaxSpeed);
        return flying;
    }
    return false;
}

bool Play(const std::vector<campath::Point> &points, std::string &error) {
    if (!g_available) return error = "the camera is not available in this game version", false;
    if (!(error = campath::Check(points)).empty()) return false;
    g_played = points;
    g_followEdited = false;
    EnterMode(Mode::Path);
    return true;
}

bool Playing() { return g_mode == Mode::Path && engine::GetSpectatorMode() == engine::kChase; }

void Off() {
    if (g_mode == Mode::Off) return;
    g_mode = Mode::Off;
    if (g_oldMode && engine::GetDemo().playing) engine::Exec("spec_mode " + std::to_string(g_oldMode));
}

const std::vector<campath::Point> &Path() { return g_edited; }
int PathVersion() { return g_version; }

void SetPath(std::vector<campath::Point> points) {
    g_edited = std::move(points);
    PathChanged();
}

std::string PlayPath() {
    std::string problem = FollowEdited();
    if (problem.empty()) playback::Jump(g_edited.front().tick, true);
    return problem;
}

void ShowPoint(size_t index) {
    if (!g_available || !DemoIsPlaying() || index >= g_edited.size()) return;
    const campath::Point &point = g_edited[index];
    if (g_edited.size() < campath::kMinPoints || !FollowEdited().empty()) {
        EnterMode(Mode::Free);
        g_view = point.view;
    }
    const engine::Demo demo = engine::GetDemo();
    if (demo.tick != point.tick || !demo.paused) playback::Jump(point.tick, false);
}

void StopPath() {
    if (g_mode == Mode::Path) EnterMode(Mode::Free);
}

Status GetStatus() {
    return {g_mode == Mode::Off ? "off" : g_mode == Mode::Free ? "free" : "path", g_view, g_speed};
}

std::string Command(const sdk::CCommand &args) {
    std::string verb = args.Arg(1);
    double value = 0;
    if (!g_available) return "the camera is not available in this game version.";
    if (args.argc == 1) {
        console::Print("afx_cam: %s  %s  speed %.0f\n", g_mode == Mode::Off ? "off" : g_mode == Mode::Free ? "on" : "path",
                       Describe(g_view).c_str(), g_speed);
        return "";
    }
    if (verb == "off" && args.argc == 2) return Off(), "";
    if (verb == "on" && args.argc == 2) {
        if (!DemoIsPlaying()) return "play a demo first.";
        EnterMode(Mode::Free); // from the view on screen, which may be a path's
        return "";
    }
    if (args.argc != 3 || (verb != "speed" && verb != "fov" && verb != "roll") || !ParseNumber(args.Arg(2), value))
        return "Usage: afx_cam on|off\n       afx_cam speed|fov|roll <number>";
    if (verb == "speed") g_speed = Clamp(value, kMinSpeed, kMaxSpeed);
    else if (g_mode != Mode::Free) return "switch the camera on first.";
    else if (verb == "fov") g_view.fov = Clamp(value, campath::kMinFov, campath::kMaxFov);
    else g_view.angles[2] = std::remainder(value, 360);
    return "";
}

std::string PathCommand(const sdk::CCommand &args) {
    std::string verb = args.Arg(1);
    double value = 0;
    if (!g_available) return "the camera is not available in this game version.";
    if (args.argc == 3 && verb == "save") return Save(args.Arg(2));
    if (args.argc == 3 && verb == "load") return Load(args.Arg(2));
    if (args.argc == 3 && verb == "remove" && ParseNumber(args.Arg(2), value)) {
        if (value != std::floor(value) || value < 1 || value > double(g_edited.size()))
            return std::string("there is no point ") + args.Arg(2) + ".";
        g_edited.erase(g_edited.begin() + int(value) - 1);
        PathChanged();
        return "";
    }
    if (args.argc == 2 && verb == "add") {
        if (!DemoIsPlaying()) return "play a demo first.";
        AddPoint();
    } else if (args.argc == 2 && verb == "clear") {
        SetPath({});
    } else if (args.argc == 2 && verb == "list") {
        for (size_t i = 0; i < g_edited.size(); i++)
            console::Print("%d: tick %d  %s\n", int(i) + 1, g_edited[i].tick, Describe(g_edited[i].view).c_str());
        console::Print("afx_path: %d points\n", int(g_edited.size()));
    } else if (args.argc == 2 && verb == "play") {
        return FollowEdited();
    } else if (args.argc == 2 && verb == "stop") {
        if (g_mode == Mode::Path) Off();
    } else {
        return "Usage: afx_path add|list|clear|play|stop\n       afx_path remove <number>\n       afx_path save|load <file>";
    }
    return "";
}

} // namespace camera
