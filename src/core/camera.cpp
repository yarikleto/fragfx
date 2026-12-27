#include "camera.h"
#include "console.h"
#include "control.h"
#include "engine.h"
#include "overlay.h"
#include "pathedit.h"
#include "playback.h"
#include "recorder.h"
#include "text.h"
#include "views.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <sys/stat.h>
#include <utility>

namespace {

using campath::View;
using Words = std::vector<std::string>;

enum class Mode { Off, Free, Path };
Mode g_mode = Mode::Off;
bool g_available = false;
View g_view;       // what the camera shows, or the game's own view while it is off
int g_oldMode = 0; // the spectator mode to return to
int g_notPlaying = 0;
campath::Path g_edited, g_played; // the user's path; the path of a job
bool g_followEdited = false;
int g_version = 0, g_pathDemo = 0;
flight::Camera g_flight;
int g_flightVersion = 0;
std::map<std::string, pathfile::Views> g_viewsOf; // by map
std::string g_map;
int g_viewsVersion = 0;
pathdraw::Choice g_drawing;
std::chrono::steady_clock::time_point g_lastFrame;

double g_pictureTick = 0;
// After going to a point the demo is a little before or after it. Until it moves, its time is that of the point.
struct {
    std::optional<double> tick;
    int landed = -1;
} g_atPoint;

// SDL scancodes. Everything else still reaches the game, so the console key and key bindings keep working.
constexpr struct { int code; flight::Key key; } kFlyKeys[] = {
    {26, flight::kForward},   {22, flight::kBack},     {4, flight::kLeft},      {7, flight::kRight},      {44, flight::kUp},
    {6, flight::kDown},       {82, flight::kLookUp},   {81, flight::kLookDown}, {80, flight::kLookLeft},  {79, flight::kLookRight},
    {20, flight::kRollLeft},  {8, flight::kRollRight}, {21, flight::kZoomIn},   {9, flight::kZoomOut},
};
constexpr int kShift = 225;
enum ActionKey { kK = 14, kL = 15, kV = 25, kReturn = 40 };
bool g_held[256]; // camera keys that are down and were kept from the game
bool g_heldButton[8];

double Clamp(double v, double low, double high) { return std::max(low, std::min(high, v)); }

const campath::Path &Followed() { return g_followEdited ? g_edited : g_played; }
double Now() { return g_atPoint.tick.value_or(g_pictureTick); }
bool PathLeavesView() { return g_mode == Mode::Path && !campath::Reaches(Followed(), Now()); }

void EnterMode(Mode mode) {
    if (g_mode == Mode::Off) {
        g_oldMode = engine::GetSpectatorMode();
        g_lastFrame = std::chrono::steady_clock::now();
    }
    if (mode == Mode::Free) g_flight.Put(g_view);
    g_notPlaying = 0;
    g_mode = mode;
}

flight::Held Held() {
    flight::Held held;
    if (!engine::HasInput()) return held;
    for (const auto &k : kFlyKeys) held.keys[k.key] = g_held[k.code];
    held.fast = g_held[kShift];
    held.leftButton = g_heldButton[1];
    held.rightButton = g_heldButton[3];
    return held;
}

void Fly() {
    const auto now = std::chrono::steady_clock::now();
    double seconds = std::min(0.1, std::chrono::duration<double>(now - g_lastFrame).count());
    g_lastFrame = now;
    if (const double movie = recorder::FrameSeconds()) seconds = movie; // even movement in the video, however slow it renders
    g_flight.Fly(Held(), seconds);
    g_view = g_flight.Shown();
}

void UpdateTime() {
    const engine::Demo demo = engine::GetDemo();
    g_pictureTick = engine::GetPictureTick();
    if (!g_atPoint.tick || playback::Busy()) return;
    if (g_atPoint.landed < 0 && std::fabs(demo.tick - *g_atPoint.tick) <= 2) g_atPoint.landed = demo.tick;
    if (!demo.paused || demo.tick != g_atPoint.landed) g_atPoint = {};
}

// The path is planned in the paused demo or from outside, and only disturbs while it plays.
void DrawPath(const float *position, const float *angles, float fov) {
    const engine::Demo demo = engine::GetDemo();
    const bool playing = g_mode == Mode::Path && !demo.paused && !PathLeavesView();
    if (!g_drawing.on || g_edited.points.empty() || !demo.playing || playing) return overlay::Clear();
    static pathdraw::Scene scene;
    static int version = -1;
    static pathdraw::Choice choice;
    const bool same = version == g_version && choice.axes == g_drawing.axes && choice.cameras == g_drawing.cameras && choice.numbers == g_drawing.numbers;
    if (!same) scene = pathdraw::Build(g_edited, choice = g_drawing), version = g_version;
    View view;
    std::copy(position, position + 3, view.position);
    std::copy(angles, angles + 3, view.angles);
    view.fov = fov;
    overlay::Push(pathdraw::Project(scene, view, overlay::Aspect(), g_drawing.numbers));
}

bool OnView(float *position, float *angles, float *fov) {
    static bool ours = false;
    if (fov) { // the picture; the same view is then used for the sound
        UpdateTime();
        if (g_mode == Mode::Free) Fly();
        ours = g_mode != Mode::Off && !PathLeavesView();
        if (ours && g_mode == Mode::Path) g_view = campath::Evaluate(Followed(), Now());
        if (!ours) {
            for (int i = 0; i < 3; i++) g_view.position[i] = position[i], g_view.angles[i] = angles[i];
            g_view.fov = *fov;
        }
    }
    if (ours) {
        for (int i = 0; i < 3; i++) position[i] = float(g_view.position[i]), angles[i] = float(g_view.angles[i]);
        if (fov) *fov = float(g_view.fov);
    }
    if (fov) DrawPath(position, angles, *fov);
    return ours;
}

double Sensitivity() {
    std::string text;
    const double sensitivity = engine::GetCvar("sensitivity", text) ? atof(text.c_str()) : 0;
    return sensitivity > 0 ? sensitivity : 2.5;
}

std::string Describe(const View &v) {
    char text[160];
    snprintf(text, sizeof text, "position %.1f %.1f %.1f  angles %.1f %.1f %.1f  fov %.1f", v.position[0], v.position[1],
             v.position[2], v.angles[0], v.angles[1], v.angles[2], v.fov);
    return text;
}

bool DemoIsPlaying() {
    engine::Demo demo = engine::GetDemo();
    return demo.playing && demo.inGame;
}

bool EndsWith(const std::string &name, const char *ending) {
    const size_t size = strlen(ending);
    return name.size() > size && text::Fits(ending, name.substr(name.size() - size));
}

std::string FileName(const std::string &name) {
    std::string file = recorder::ResolvePath(name);
    return EndsWith(file, ".json") || EndsWith(file, ".xml") ? file : file + ".json";
}

std::string WriteNew(const std::string &file, const std::string &content) {
    struct stat st;
    if (!stat(file.c_str(), &st)) return file + " already exists";
    std::ofstream out(file);
    out << content;
    out.close();
    return out ? "" : "cannot write " + file;
}

std::string ReadAll(const std::string &file, std::string &content) {
    std::ifstream in(file);
    std::ostringstream text;
    if (!in || !(text << in.rdbuf())) return "cannot read " + file;
    content = text.str();
    return "";
}

bool GetFileClock(pathfile::Clock &clock) {
    const engine::MatchClock match = engine::GetMatchClock();
    if (!DemoIsPlaying() || match.start < 0) return false;
    clock = {match.start / match.rate, match.rate};
    return true;
}
constexpr const char *kNoClock = "play the demo of this path first; files of HLAE count in seconds of the match.";

void PathChanged() {
    g_version++;
    g_pathDemo = engine::GetDemo().totalTicks;
    if (g_mode == Mode::Path && g_followEdited && g_edited.points.size() < campath::kMinPoints) EnterMode(Mode::Free);
}

// A new point gets a whole tick, so that adding again at the same place replaces it.
double NowForPoint() { return g_atPoint.tick.value_or(std::max(0.0, std::floor(g_pictureTick + 0.5))); }

std::string AddPoint() {
    campath::Point point{NowForPoint(), g_view};
    for (double &angle : point.view.angles) angle = std::remainder(angle, 360);
    point.view.fov = Clamp(point.view.fov, campath::kMinFov, campath::kMaxFov);
    if (const std::string problem = campath::Check(point.view); !problem.empty()) return problem + ".";
    auto &points = g_edited.points;
    auto at = std::lower_bound(points.begin(), points.end(), point.tick, [](const campath::Point &p, double tick) { return p.tick < tick; });
    const bool replace = at != points.end() && at->tick == point.tick;
    if (replace) point.selected = at->selected, *at = point;
    else at = points.insert(at, point);
    PathChanged();
    console::Print("afx_path: %s point %d at tick %.10g\n", replace ? "replaced" : "added", int(at - points.begin()) + 1, point.tick);
    return "";
}

std::string FollowEdited() {
    if (!g_available) return "the camera is not available in this game version.";
    if (!DemoIsPlaying()) return "play a demo first.";
    std::string error = campath::Check(g_edited.points);
    if (!error.empty()) return error + ".";
    g_followEdited = true;
    EnterMode(Mode::Path);
    return "";
}

bool Act(int key) {
    switch (key) {
    case kK:
        if (const std::string problem = AddPoint(); !problem.empty()) console::Print("afx_path: %s\n", problem.c_str());
        return true;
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
    const std::string file = FileName(name);
    const bool xml = EndsWith(file, ".xml");
    pathfile::Clock clock;
    std::string error = campath::Check(g_edited.points);
    if (error.empty() && xml && !GetFileClock(clock)) return kNoClock;
    if (error.empty()) error = WriteNew(file, xml ? pathfile::ToXml(g_edited, clock) : pathfile::ToJson(g_edited));
    if (error.empty()) console::Print("afx_path: saved %s (%d points)\n", file.c_str(), int(g_edited.points.size()));
    return error;
}

std::string Load(const std::string &name) {
    const std::string file = FileName(name);
    std::string content, error = ReadAll(file, content);
    if (!error.empty()) return error;
    pathfile::Clock clock;
    const bool xml = pathfile::IsXml(content);
    if (xml && !GetFileClock(clock)) return kNoClock;
    if (!(xml ? pathfile::FromXml(content, clock, g_edited, error) : pathfile::FromJson(content, g_edited, error))) return file + ": " + error;
    PathChanged();
    console::Print("afx_path: loaded %s (%d points)\n", file.c_str(), int(g_edited.points.size()));
    return "";
}

std::string ViewsCommand(const Words &words) {
    pathfile::Views &stored = g_viewsOf[g_map];
    if (words.size() == 2 && (words[0] == "save" || words[0] == "load")) {
        const std::string file = FileName(words[1]);
        std::string content, error;
        if (words[0] == "save") {
            if (stored.empty()) return "there are no stored views.";
            error = WriteNew(file, EndsWith(file, ".xml") ? pathfile::ToXml(stored) : pathfile::ToJson(stored));
            if (error.empty()) console::Print("afx_cam: saved %s (%d views)\n", file.c_str(), int(stored.size()));
            return error;
        }
        pathfile::Views loaded;
        if (!(error = ReadAll(file, content)).empty()) return error;
        if (!(pathfile::IsXml(content) ? pathfile::FromXml(content, loaded, error) : pathfile::FromJson(content, loaded, error)))
            return file + ": " + error;
        for (const auto &[name, view] : loaded) stored[name] = view;
        g_viewsVersion++;
        console::Print("afx_cam: loaded %s (%d views)\n", file.c_str(), int(loaded.size()));
        return "";
    }
    if (words.size() > 1 && words[0] == "show" && g_mode != Mode::Free) return "switch the camera on first.";
    const views::Result result = views::Run(stored, words, g_view, g_mode == Mode::Free ? g_flight.Aim() : g_view);
    if (!result.problem.empty()) return result.problem;
    if (result.changed) g_viewsVersion++;
    if (result.moved) g_flight.AimAt(result.view);
    std::istringstream lines(result.said);
    for (std::string line; std::getline(lines, line);) console::Print("afx_cam: %s\n", line.c_str());
    return "";
}

std::string SettingCommand(const Words &words) {
    if (words.empty()) {
        for (int i = 0; i < flight::kSettings; i++)
            console::Print("%s %s%s\n", flight::kTable[i].name, g_flight.Value(i).c_str(), g_flight.IsUsual(i) ? "" : "  (changed)");
        return "";
    }
    if (words.size() == 1 && words[0] == "default") g_flight.SetUsual();
    else if (words.size() != 2) return "Usage: afx_cam set\n       afx_cam set <name> <value>|default\n       afx_cam set default";
    else if (const std::string problem = g_flight.Set(words[0], words[1]); !problem.empty()) return problem;
    g_flightVersion++;
    return "";
}

// Puts the camera to three numbers, of which * keeps one.
std::string AimCommand(const Words &words) {
    const bool position = words[0] == "position";
    if (words.size() != 4) return position ? "Usage: afx_cam position <x>|* <y>|* <z>|*" : "Usage: afx_cam angles <pitch>|* <yaw>|* <roll>|*";
    if (g_mode != Mode::Free) return "switch the camera on first.";
    View view = g_flight.Aim();
    double *numbers = position ? view.position : view.angles;
    for (size_t i = 0; i < 3; i++)
        if (words[i + 1] != "*" && !text::ReadNumber(words[i + 1], numbers[i])) return words[i + 1] + " is not a number.";
    if (const std::string problem = campath::Check(view); !problem.empty()) return problem + ".";
    g_flight.AimAt(view);
    return "";
}

std::string DrawCommand(const Words &words) {
    constexpr const char *kUsage = "Usage: afx_path draw on|off\n       afx_path draw axes|cameras on|off\n       afx_path draw numbers <size>|off";
    const std::string last = words.back();
    const bool on = last == "on";
    double size = 0;
    if (words.size() == 2 && (on || last == "off")) g_drawing.on = on;
    else if (words.size() == 3 && words[1] == "axes" && (on || last == "off")) g_drawing.axes = on;
    else if (words.size() == 3 && words[1] == "cameras" && (on || last == "off")) g_drawing.cameras = on;
    else if (words.size() == 3 && words[1] == "numbers" && (last == "off" || text::ReadNumber(last, size))) {
        if (last != "off" && (size < pathdraw::kMinNumbers || size > pathdraw::kMaxNumbers)) return "the size must be from 8 to 200, or off.";
        g_drawing.numbers = size;
    } else {
        return kUsage;
    }
    return "";
}

std::string EditCommand(const Words &words) {
    const std::string &verb = words[0];
    const bool usesNow = verb == "move" || verb == "length" || verb == "offset" ||
                         std::any_of(words.begin(), words.end(), [](const std::string &w) { return w == "here" || !w.compare(0, 3, "now"); });
    const double rate = engine::GetMatchClock().rate;
    if (usesNow && (!DemoIsPlaying() || !(rate > 0))) return "play a demo first.";
    std::string said;
    const std::string problem = pathedit::Run(g_edited, words, {NowForPoint(), rate, g_view}, said);
    if (!problem.empty()) return problem;
    if (!said.empty()) console::Print("afx_path: %s\n", said.c_str());
    PathChanged();
    return "";
}

void ListPath() {
    for (size_t i = 0; i < g_edited.points.size(); i++) {
        const campath::Point &p = g_edited.points[i];
        console::Print("%d: tick %.10g  %s%s\n", int(i) + 1, p.tick, Describe(p.view).c_str(), p.selected ? "  selected" : "");
    }
    auto way = [](campath::Part part) { return g_edited.straight[part] ? "line" : "curve"; };
    console::Print("afx_path: %d points, position %s, angles %s, fov %s, hold %s", int(g_edited.points.size()), way(campath::kPosition),
                   way(campath::kAngles), way(campath::kFov), g_edited.hold ? "on" : "off");
    const double rate = engine::GetMatchClock().rate;
    if (g_edited.offset != 0 && rate > 0) console::Print(", shifted by %+.3f seconds", g_edited.offset / rate);
    console::Print("\n");
}

void FollowMap() {
    const std::string map = engine::GetMap();
    if (map.empty() || map == g_map) return;
    pathfile::Views loadedBefore;
    if (g_map.empty()) loadedBefore.swap(g_viewsOf[g_map]);
    g_map = map;
    g_viewsOf[map].merge(loadedBefore);
    g_viewsVersion++;
}

} // namespace

namespace camera {

bool Init() { return g_available = engine::HookView(OnView); }

void OnTick() {
    engine::Demo demo = engine::GetDemo();
    FollowMap();
    if (!demo.playing) overlay::Clear();
    if (g_mode == Mode::Off) return;
    // Jumping back in a demo loads it again, so only a longer absence means that it was closed.
    g_notPlaying = demo.playing ? 0 : g_notPlaying + 1;
    if (g_notPlaying > 300) return Off();
    // Chase mode is the one in which the watched player has a body. The game changes it by itself, for example
    // when that player dies. Commands run in the next pass, so do not repeat them in every one.
    static int pause = 0;
    static bool left = false;
    const bool leaves = PathLeavesView();
    if (leaves != std::exchange(left, leaves)) {
        pause = 0;
        if (leaves && g_oldMode) engine::Exec("spec_mode " + std::to_string(g_oldMode));
    }
    if (demo.inGame && !leaves && --pause <= 0 && engine::GetSpectatorMode() != engine::kChase) {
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
        if (key != kShift && std::none_of(std::begin(kFlyKeys), std::end(kFlyKeys), [&](const auto &k) { return k.code == key; })) return false;
        // A release goes to whoever got the press.
        if (type == 0x301) return std::exchange(g_held[key], false);
        return flying && (g_held[key] = true);
    }
    case 0x400: // mouse moved
        if (flying) g_flight.Mouse(Held(), number(28), number(32), Sensitivity());
        return flying;
    case 0x401: case 0x402: { // mouse button down, up: they would change the watched player
        bool &held = g_heldButton[event[16] & 7];
        if (type == 0x402) return std::exchange(held, false);
        return flying && (held = true);
    }
    case 0x403: // wheel
        if (flying) g_flight.Wheel(Held(), number(20));
        return flying;
    }
    return false;
}

bool Play(const campath::Path &path, std::string &error) {
    if (!g_available) return error = "the camera is not available in this game version", false;
    if (!(error = campath::Check(path.points)).empty()) return false;
    g_played = path;
    g_followEdited = false;
    g_atPoint = {};
    EnterMode(Mode::Path);
    return true;
}

bool Playing() { return g_mode == Mode::Path && (PathLeavesView() || engine::GetSpectatorMode() == engine::kChase); }

void Off() {
    if (g_mode == Mode::Off) return;
    g_mode = Mode::Off;
    if (g_oldMode && engine::GetDemo().playing) engine::Exec("spec_mode " + std::to_string(g_oldMode));
}

const campath::Path &Path() { return g_edited; }
int PathVersion() { return g_version; }

void SetPath(campath::Path path) {
    g_edited = std::move(path);
    PathChanged();
}

std::string PlayPath() {
    std::string problem = FollowEdited();
    if (problem.empty()) g_atPoint = {}, playback::Jump(int(g_edited.points.front().tick), true);
    return problem;
}

void ShowPoint(size_t index) {
    if (!g_available || !DemoIsPlaying() || index >= g_edited.points.size()) return;
    const campath::Point &point = g_edited.points[index];
    if (g_edited.points.size() < campath::kMinPoints || !FollowEdited().empty()) {
        g_view = point.view;
        EnterMode(Mode::Free);
    }
    const engine::Demo demo = engine::GetDemo();
    const int tick = std::max(1, int(point.tick));
    g_atPoint = {point.tick, -1};
    if (demo.tick != tick || !demo.paused) playback::Jump(tick, false);
}

void StopPath() {
    if (g_mode == Mode::Path) EnterMode(Mode::Free);
}

const flight::Camera &Flight() { return g_flight; }
int FlightVersion() { return g_flightVersion; }

std::string SetFlight(const std::vector<std::string> &settings) {
    flight::Camera changed = g_flight;
    std::string last;
    changed.SetUsual();
    for (size_t i = 0; i + 1 < settings.size(); i += 2)
        if (const std::string problem = changed.Set(settings[i], settings[i + 1]); !problem.empty()) last = problem;
    g_flight = changed;
    g_flightVersion++;
    return last;
}

int PathDemo() { return g_pathDemo; }
const std::string &Map() { return g_map; }
const pathfile::Views &Views() { return g_viewsOf[g_map]; }
int ViewsVersion() { return g_viewsVersion; }
void SetViews(const std::string &map, pathfile::Views views) {
    g_viewsOf[map] = std::move(views);
    g_viewsVersion++;
}

Status GetStatus() {
    return {g_mode == Mode::Off ? "off" : g_mode == Mode::Free ? "free" : "path", g_view, g_flight.Speed(), g_drawing};
}

std::string Command(const sdk::CCommand &args) {
    // The game would take words apart at signs like : or '.
    const Words words = text::Words(args.AllArgs());
    const std::string verb = words.empty() ? "" : words[0];
    const Words rest(words.begin() + !words.empty(), words.end());
    double value = 0;
    if (!g_available) return "the camera is not available in this game version.";
    if (words.empty()) {
        console::Print("afx_cam: %s  %s  speed %.0f\n", g_mode == Mode::Off ? "off" : g_mode == Mode::Free ? "on" : "path",
                       Describe(g_view).c_str(), g_flight.Speed());
        return "";
    }
    if (verb == "off" && rest.empty()) return Off(), "";
    if (verb == "on" && rest.empty()) {
        if (!DemoIsPlaying()) return "play a demo first.";
        EnterMode(Mode::Free); // from the view on screen, which may be a path's
        return "";
    }
    if (verb == "set") return SettingCommand(rest);
    if (verb == "views") return ViewsCommand(rest);
    if (verb == "position" || verb == "angles") return AimCommand(words);
    if (rest.size() != 1 || (verb != "speed" && verb != "fov" && verb != "roll") || !text::ReadNumber(rest[0], value))
        return "Usage: afx_cam on|off\n       afx_cam speed|fov|roll <number>\n       afx_cam position|angles <number>|* <number>|* <number>|*\n"
               "       afx_cam set\n       afx_cam set <name> <value>|default\n       afx_cam views add|show|remove|list|clear|save|load";
    if (verb == "speed") return g_flight.SetSpeed(value), "";
    if (g_mode != Mode::Free) return "switch the camera on first.";
    View view = g_flight.Aim();
    if (verb == "fov") view.fov = Clamp(value, campath::kMinFov, campath::kMaxFov);
    else view.angles[2] = std::remainder(value, 360);
    g_flight.AimAt(view);
    return "";
}

std::string PathCommand(const sdk::CCommand &args) {
    const Words words = text::Words(args.AllArgs());
    const std::string verb = words.empty() ? "" : words[0];
    double value = 0;
    if (!g_available) return "the camera is not available in this game version.";
    if (words.size() == 2 && verb == "save") return Save(words[1]);
    if (words.size() == 2 && verb == "load") return Load(words[1]);
    if (words.size() == 2 && verb == "remove" && text::ReadNumber(words[1], value)) {
        if (value != std::floor(value) || value < 1 || value > double(g_edited.points.size())) return "there is no point " + words[1] + ".";
        g_edited.points.erase(g_edited.points.begin() + int(value) - 1);
        PathChanged();
        return "";
    }
    if (verb == "draw") return DrawCommand(words);
    if (pathedit::Knows(verb)) return EditCommand(words);
    if (words.size() == 1 && verb == "add") {
        if (!DemoIsPlaying()) return "play a demo first.";
        return AddPoint();
    } else if (words.size() == 1 && verb == "list") {
        ListPath();
    } else if (words.size() == 1 && verb == "play") {
        g_atPoint = {};
        return FollowEdited();
    } else if (words.size() == 1 && verb == "stop") {
        if (g_mode == Mode::Path) Off();
    } else {
        return "Usage: afx_path add|list|clear|play|stop\n       afx_path remove <number>\n       afx_path save|load <file>\n"
               "       afx_path select|move|length|place|angles|fov|turn|anchor|offset\n       afx_path smooth|hold|draw";
    }
    return "";
}

} // namespace camera
