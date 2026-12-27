#include "../src/core/camera.h"
#include "../src/core/console.h"
#include "../src/core/control.h"
#include "../src/core/engine.h"
#include "../src/core/overlay.h"
#include "../src/core/playback.h"
#include "../src/core/recorder.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

static engine::Demo g_demo{true, true, false, 0, 10000};
static engine::ViewCallback g_onView;
static double g_pictureTick = 0;
static std::string g_map, g_done;

namespace engine {
Demo GetDemo() { return g_demo; }
std::string GetMap() { return g_map; }
double GetPictureTick() { return g_pictureTick; }
MatchClock GetMatchClock() { return {1000, 128}; }
int GetSpectatorMode() { return kChase; }
bool Exec(const std::string &command) { return g_done += command + ";", true; }
bool GetCvar(const char *, std::string &) { return false; }
bool HasInput() { return true; }
bool HookView(ViewCallback callback) { return g_onView = callback, true; }
} // namespace engine
namespace console {
void Print(const char *, ...) {}
} // namespace console
namespace control {
bool RecordKey() { return false; }
} // namespace control
namespace overlay {
double Aspect() { return 4.0 / 3; }
void Push(std::vector<pathdraw::Line>) {}
void Clear() {}
} // namespace overlay
namespace playback {
void Jump(int, bool) {}
bool Busy() { return false; }
} // namespace playback
namespace recorder {
double FrameSeconds() { return 1 / 60.0; }
std::string ResolvePath(std::string name) { return name; }
} // namespace recorder

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}

static sdk::CCommand Line(const std::string &line) {
    sdk::CCommand args{};
    strcpy(args.argSBuffer, line.c_str());
    args.argv0Size = int(line.find(' '));
    return args;
}
static std::string Cam(const std::string &rest) { return camera::Command(Line("afx_cam " + rest)); }
static std::string PathOf(const std::string &rest) { return camera::PathCommand(Line("afx_path " + rest)); }

constexpr float kPlayer = -777;
static float Look(double tick, float player = kPlayer) { // where the picture is, on the x axis
    g_pictureTick = tick, g_demo.tick = int(tick);
    float position[3] = {player, 0, 0}, angles[3] = {0, 0, 0}, fov = 90;
    g_onView(position, angles, &fov);
    camera::OnTick();
    return position[0];
}

static campath::Path Flight() {
    campath::Path path;
    path.points = {{128, {{100, 0, 0}, {0, 0, 0}, 90}}, {256, {{200, 0, 0}, {0, 0, 0}, 90}}};
    return path;
}

static void Ends() {
    std::string error;
    campath::Path path = Flight();
    Expect("follows", camera::Play(path, error) && Look(128) == 100 && Look(256) == 200);
    Expect("holds the first and the last point", Look(100) == 100 && Look(300) == 200);
    camera::Off();
    path.hold = false;
    Expect("or shows the player there", camera::Play(path, error) && Look(100) == kPlayer && Look(128) == 100 && Look(300) == kPlayer);
    camera::Off();
}

static void Outside() {
    camera::SetPath({});
    Look(400, 70000);
    Expect("no point outside the map", !PathOf("add").empty() && camera::Path().points.empty());
    Expect("no view outside the map", !Cam("views add far").empty() && camera::Views().empty());
    Look(401, 60000);
    Expect("but near its end", PathOf("add").empty() && Cam("views add near").empty() && camera::Views().size() == 1);
}

static void Maps() {
    const campath::View view{{1, 2, 3}, {0, 0, 0}, 90};
    g_map = "de_first", Look(499);
    Expect("views from before a demo belong to the first map", camera::Views().count("near") == 1);
    camera::SetViews("de_a", {{"A", view}});
    camera::SetViews("de_b", {});
    g_map = "de_a", Look(500);
    const int version = camera::ViewsVersion();
    Expect("shows the views of the map", camera::Map() == "de_a" && camera::Views().count("A"));
    g_map = "", Look(501);
    Expect("keeps them while the demo loads", camera::Map() == "de_a" && camera::ViewsVersion() == version);
    g_map = "de_b", Look(502);
    Expect("not on another map", !camera::Views().count("A") && camera::ViewsVersion() > version);
    g_map = "de_a", Look(503);
    Expect("again on the first one", camera::Views().count("A") == 1);
}

static void Demos() {
    camera::SetPath(Flight());
    Expect("knows the demo of the path", camera::PathDemo() == 10000);
    g_demo.totalTicks = 77;
    Look(600);
    Expect("also after another one was opened", camera::PathDemo() == 10000);
    PathOf("select points 1");
    Expect("until it is changed there", camera::PathDemo() == 77);
}

static void Settings() {
    const int version = camera::FlightVersion();
    const std::string problem = camera::SetFlight({"mouse", "2", "nonsense", "1", "keys", "99999", "wheel", "zoom"});
    const auto value = [](const char *name) {
        for (int i = 0; i < flight::kSettings; i++)
            if (!strcmp(flight::kTable[i].name, name)) return camera::Flight().Value(i);
        return std::string();
    };
    Expect("a wrong setting does not stop the others", !problem.empty() && value("mouse") == "2" && value("wheel") == "zoom" && value("keys") == "1");
    Expect("and all are told again", camera::FlightVersion() > version);
}

int main() {
    camera::Init();
    Ends();
    Outside();
    Maps();
    Demos();
    Settings();
    return g_failed != 0;
}
