// Tests how the free camera flies, the stored views, and the lines of a drawn path.
#include "../src/core/flight.h"
#include "../src/core/pathdraw.h"
#include "../src/core/text.h"
#include "../src/core/views.h"
#include <cmath>
#include <cstdio>

using campath::View;
using flight::Camera;
using flight::Held;

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}
static bool Near(double a, double b, double by = 1e-9) { return std::fabs(a - b) <= by; }
static double Turned(double a, double b) { return std::fabs(std::remainder(a - b, 360)); }
static bool Same(const View &a, const View &b, double by = 1e-9) {
    bool same = Near(a.fov, b.fov, by);
    for (int i = 0; i < 3; i++) same &= Near(a.position[i], b.position[i], by) && Turned(a.angles[i], b.angles[i]) <= by;
    return same;
}
static Held Keys(std::initializer_list<flight::Key> keys) {
    Held held;
    for (flight::Key key : keys) held.keys[key] = true;
    return held;
}
static View Flown(std::initializer_list<flight::Key> keys, std::initializer_list<const char *> settings = {}, View from = {}, double seconds = 1) {
    Camera camera;
    camera.Put(from);
    for (const char *setting : settings) {
        const auto words = text::Words(setting);
        if (!camera.Set(words[0], words[1]).empty()) printf("wrong setting: %s\n", setting), g_failed++;
    }
    camera.Fly(Keys(keys), seconds);
    return camera.Shown();
}

static void Usual() {
    using namespace flight;
    Expect("forward", Same(Flown({kForward}), {{400, 0, 0}, {0, 0, 0}, 90}));
    Expect("right", Same(Flown({kRight}), {{0, -400, 0}, {0, 0, 0}, 90}));
    Expect("up", Same(Flown({kUp}, {}, {{0, 0, 0}, {60, 20, 0}, 90}), {{0, 0, 400}, {60, 20, 0}, 90}));
    Expect("forward follows the view", Same(Flown({kForward}, {}, {{0, 0, 0}, {30, 90, 0}, 90}), {{0, 400 * std::cos(M_PI / 6), -200}, {30, 90, 0}, 90}));
    const double half = 400 / std::sqrt(2);
    Expect("two keys are not faster", Same(Flown({kForward, kLeft}), {{half, half, 0}, {0, 0, 0}, 90}));
    Expect("against each other", Same(Flown({kForward, kBack}), {}));
    Expect("rolls", Same(Flown({kRollRight}), {{0, 0, 0}, {0, 0, 45}, 90}) && Same(Flown({kRollLeft}), {{0, 0, 0}, {0, 0, -45}, 90}));
    Expect("zooms", Flown({kZoomOut}).fov == 130 && Flown({kZoomIn}).fov == 50 && Flown({kZoomIn}, {}, {}, 9).fov == 1);
    Expect("looks with the arrow keys", Same(Flown({kLookLeft}, {}, {}, 0.5), {{0, 0, 0}, {0, 45, 0}, 90}) && Same(Flown({kLookRight, kLookDown}, {}, {}, 0.5), {{0, 0, 0}, {45, -45, 0}, 90}) &&
                                             Flown({kLookUp}, {}, {}, 9).angles[0] == -89);
    Camera camera;
    Held fast = Keys({kForward});
    fast.fast = true;
    camera.Fly(fast, 0.5);
    Expect("four times as fast", camera.Shown().position[0] == 800);
    camera.Put({});
    camera.Mouse({}, 100, 50, 2);
    Expect("turns with the mouse", Same(camera.Shown(), {{0, 0, 0}, {2.2, -4.4, 0}, 90}));
    camera.Put({{0, 0, 0}, {0, 0, 0}, 45});
    camera.Mouse({}, 100, 0, 2);
    Expect("more slowly when zoomed in", Near(camera.Shown().angles[1], -2.2));
    camera.Wheel({}, 2);
    Expect("the wheel changes the speed", Near(camera.Speed(), 400 * 1.15 * 1.15));
    camera.Wheel({}, 99);
    camera.SetSpeed(99999);
    Expect("not beyond the limit", camera.Speed() == 5000);
}

static void Settings() {
    using namespace flight;
    Expect("slower upwards", Flown({kUp}, {"key-up 0.5"}).position[2] == 200 && Flown({kForward}, {"key-up 0.5"}).position[0] == 400);
    Expect("all keys", Flown({kForward}, {"keys 2"}).position[0] == 800 && Flown({kZoomOut}, {"keys 0.5"}).fov == 110 && Near(Flown({kLookLeft}, {"keys 0.5"}).angles[1], 45));
    const struct { Key key; const char *setting; View view; } each[] = {
        {kForward, "key-forward 2", {{800, 0, 0}, {0, 0, 0}, 90}},     {kBack, "key-back 2", {{-800, 0, 0}, {0, 0, 0}, 90}},
        {kLeft, "key-left 2", {{0, 800, 0}, {0, 0, 0}, 90}},           {kRight, "key-right 2", {{0, -800, 0}, {0, 0, 0}, 90}},
        {kDown, "key-down 2", {{0, 0, -800}, {0, 0, 0}, 90}},          {kLookUp, "key-look-up 20", {{0, 0, 0}, {-20, 0, 0}, 90}},
        {kLookDown, "key-look-down 20", {{0, 0, 0}, {20, 0, 0}, 90}},  {kLookLeft, "key-look-left 20", {{0, 0, 0}, {0, 20, 0}, 90}},
        {kLookRight, "key-look-right 20", {{0, 0, 0}, {0, -20, 0}, 90}}, {kRollLeft, "key-roll-left 20", {{0, 0, 0}, {0, 0, -20}, 90}},
        {kRollRight, "key-roll-right 20", {{0, 0, 0}, {0, 0, 20}, 90}}, {kZoomIn, "key-zoom-in 20", {{0, 0, 0}, {0, 0, 0}, 70}},
        {kZoomOut, "key-zoom-out 20", {{0, 0, 0}, {0, 0, 0}, 110}},
    };
    for (const auto &e : each) Expect(e.setting, Same(Flown({e.key}, {e.setting}), e.view));

    auto moved = [](std::initializer_list<const char *> settings, int x, int y, bool left, bool right, int wheel = 0) {
        Camera camera;
        for (const char *setting : settings) camera.Set(text::Words(setting)[0], text::Words(setting)[1]);
        Held held;
        held.leftButton = left, held.rightButton = right;
        if (x || y) camera.Mouse(held, x, y, 1);
        if (wheel) camera.Wheel(held, wheel);
        return camera;
    };
    Expect("reversed mouse", Near(moved({"mouse-look -1"}, 0, 100, false, false).Shown().angles[0], -2.2) && Near(moved({"mouse-turn 2"}, 100, 0, false, false).Shown().angles[1], -4.4));
    Expect("all of the mouse", Near(moved({"mouse 3"}, 100, 0, false, false).Shown().angles[1], -6.6));
    Expect("buttons do nothing usually", Same(moved({}, 0, 100, true, false).Shown(), {{0, 0, 0}, {2.2, 0, 0}, 90}));
    Expect("left button flies forward", Same(moved({"mouse-buttons on"}, 0, -100, true, false).Shown(), {{200, 0, 0}, {0, 0, 0}, 90}));
    Expect("right button flies up", Same(moved({"mouse-buttons on"}, 100, -100, false, true).Shown(), {{0, -200, 200}, {0, 0, 0}, 90}));
    const struct { const char *setting; int x, y; bool left; View view; } sides[] = {
        {"mouse-forward 2", 0, -10, true, {{40, 0, 0}, {0, 0, 0}, 90}}, {"mouse-back 2", 0, 10, true, {{-40, 0, 0}, {0, 0, 0}, 90}},
        {"mouse-left 2", -10, 0, true, {{0, 40, 0}, {0, 0, 0}, 90}},    {"mouse-right 2", 10, 0, true, {{0, -40, 0}, {0, 0, 0}, 90}},
        {"mouse-up 2", 0, -10, false, {{0, 0, 40}, {0, 0, 0}, 90}},     {"mouse-down 2", 0, 10, false, {{0, 0, -40}, {0, 0, 0}, 90}},
    };
    for (const auto &s : sides) Expect(s.setting, Same(moved({"mouse-buttons on", s.setting}, s.x, s.y, s.left, !s.left).Shown(), s.view));
    Expect("the wheel zooms", moved({"wheel zoom"}, 0, 0, false, false, 2).Shown().fov == 80 && moved({"wheel zoom", "mouse-zoom-out 1"}, 0, 0, false, false, -2).Shown().fov == 92 &&
                                  moved({"wheel zoom", "mouse-zoom-in 2"}, 0, 0, false, false, 1).Shown().fov == 88);
    Expect("step of the wheel", moved({"wheel-step 2"}, 0, 0, false, false, 1).Speed() == 800);
    Camera zoom;
    zoom.Set("wheel", "zoom");
    Held shift;
    shift.fast = true;
    zoom.Wheel(shift, 1);
    Expect("Shift and the wheel change the speed then", zoom.Speed() > 400 && zoom.Shown().fov == 90);

    Camera camera;
    for (const char *wrong : {"smoth on", "smooth yes", "smooth 1", "keys -1", "keys 101", "keys x", "keys nan", "wheel-step 0.5", "wheel-step 9", "wheel fast", "smooth-time -1", "mouse-turn -101"}) {
        const auto words = text::Words(wrong);
        Expect(wrong, !camera.Set(words[0], words[1]).empty() && camera.IsUsual(kSmooth) && camera.IsUsual(kKeySpeed) && camera.IsUsual(kSmoothMove));
    }
    Expect("says what is allowed", camera.Set("keys", "x") == "keys must be a number from 0 to 100, or default." && camera.Set("wheel", "x") == "wheel must be speed, zoom or default.");
    camera.Set("smooth-time", "2");
    Expect("one time for all three", camera.Value(kSmoothMove) == "2" && camera.Value(kSmoothTurn) == "2" && camera.Value(kSmoothZoom) == "2");
    camera.Set("smooth-turn", "default");
    camera.Set("smooth", "on");
    Expect("one back to usual", camera.IsUsual(kSmoothTurn) && !camera.IsUsual(kSmoothMove) && camera.Value(kSmooth) == "on" && camera.Value(kWheelStep) == "1.15");
    camera.SetUsual();
    bool usual = true;
    for (int i = 0; i < kSettings; i++) usual &= camera.IsUsual(i) && camera.Set(kTable[i].name, camera.Value(i)).empty() && camera.IsUsual(i);
    Expect("all back to usual", usual);
}

static void Smooth() {
    using namespace flight;
    const View start{{0, 0, 0}, {0, 170, 0}, 90}, end{{100, -40, 8}, {20, -150, 30}, 30};
    for (int fps : {30, 300}) {
        Camera camera;
        camera.Put(start);
        camera.Set("smooth", "on");
        camera.Set("smooth-move", "0.5"), camera.Set("smooth-turn", "1"), camera.Set("smooth-zoom", "0.25");
        camera.AimAt(end);
        bool exact = Same(camera.Shown(), start), shortWay = true;
        for (int frame = 1; frame <= fps; frame++) {
            camera.Fly({}, 1.0 / fps);
            const View &v = camera.Shown();
            if (frame == fps / 2) exact &= Near(v.position[0], 50) && Near(v.position[1], -20);
            if (frame == fps / 2) exact &= Near(std::tan(v.fov * M_PI / 360), std::tan(M_PI / 12) + (1 - std::tan(M_PI / 12)) / 4, 1e-9);
            shortWay &= Turned(v.angles[1], 190) <= 21;
        }
        Expect(("half of the way after its time at " + std::to_string(fps) + " frames a second").c_str(), exact && Near(camera.Shown().position[0], 75));
        Expect("turns the short way", shortWay && !Same(camera.Shown(), end, 1));
        for (int frame = 0; frame < 60 * fps; frame++) camera.Fly({}, 1.0 / fps);
        Expect("arrives", Same(camera.Shown(), end, 1e-3));
    }
    Camera camera;
    camera.Set("smooth", "on");
    camera.Fly(Keys({kForward}), 0.1);
    Expect("starts softly", camera.Shown().position[0] > 0 && camera.Shown().position[0] < 40 && camera.Aim().position[0] == 40);
    camera.Set("smooth", "off");
    Expect("arrives when switched off", camera.Shown().position[0] == 40);
}

static void Tilted() {
    const View tilted{{0, 0, 0}, {0, 0, 90}, 90};
    auto turned = [&](const char *with, View from, int x, int y) {
        Camera camera;
        camera.Put(from);
        camera.Set("turn-with-tilt", with);
        camera.Mouse({}, x, y, 1);
        return camera.Shown();
    };
    const View v = turned("on", tilted, -1000, 0);
    Expect("turns around its own axes", Near(std::fabs(v.angles[0]), 22) && Turned(v.angles[1], 0) < 1e-6 && Turned(v.angles[2], 90) < 1e-6);
    Expect("or around those of the map", Same(turned("off", tilted, -1000, 0), {{0, 0, 0}, {0, 22, 90}, 90}));
    Expect("without tilt it is the same", Same(turned("on", {}, -1000, 0), turned("off", {}, -1000, 0)) && Same(turned("on", {}, 0, 500), turned("off", {}, 0, 500)));
}

static void Stored() {
    pathfile::Views stored;
    const View now{{1, 2, 3}, {4, 5, 6}, 70}, other{{10, 20, 30}, {40, 50, 60}, 80};
    auto run = [&](const std::string &line) { return views::Run(stored, text::Words(line), now, other); };
    Expect("stores what is on the screen", run("add \"A site\"").changed && Same(stored["A site"], now));
    Expect("everything", Same(run("show \"A site\"").view, now) && run("show \"A site\"").moved);
    Expect("only the angles", Same(run("show \"A site\" angles").view, {{10, 20, 30}, {4, 5, 6}, 80}));
    Expect("position and fov", Same(run("show \"A site\" position fov").view, {{1, 2, 3}, {40, 50, 60}, 70}));
    Expect("lists", run("list").said.find("A site: position 1.0 2.0 3.0") == 0 && run("list").said.find("1 views") != std::string::npos);
    for (const char *wrong : {"", "show", "show B", "show \"A site\" roll", "remove B", "add", "add a b", "what", "list 1", "clear 1"}) {
        const views::Result r = run(wrong);
        Expect((std::string("views ") + wrong).c_str(), !r.problem.empty() && !r.changed && !r.moved && stored.size() == 1);
    }
    run("add b");
    Expect("removes one", run("remove \"A site\"").changed && stored.size() == 1 && stored.count("b"));
    Expect("removes all", run("clear").changed && stored.empty() && !run("clear").changed);
}

static void Drawn() {
    using namespace pathdraw;
    campath::Path path;
    path.points = {{0, {{100, 0, 0}, {0, 0, 0}, 90}, false}, {100, {{100, -100, 0}, {0, 0, 0}, 90}, true}};
    Choice choice{true, false, false, 0};
    const Scene scene = Build(path, choice);
    Expect("a line and two points", scene.strokes.size() == 24 + 6 && scene.labels.empty());
    auto lines = Project(scene, {}, 4.0 / 3, 0);
    Expect("from the middle to the right edge", Near(lines[0].from[0], 0) && Near(lines[0].from[1], 0) && Near(lines[23].to[0], 1) && Near(lines[23].to[1], 0));
    Expect("wide pictures show more", Near(Project(scene, {}, 2, 0)[23].to[0], 2.0 / 3));
    Expect("up is up", Project(Scene{{{{{100, 0, 0}}, {{100, 0, 50}}, {}}}, {}}, {}, 4.0 / 3, 0)[0].to[1] > 0.6);
    Expect("nothing from behind", Project(scene, {{0, 0, 0}, {0, 180, 0}, 90}, 4.0 / 3, 0).empty());
    const auto cut = Project(Scene{{{{{-100, 0, -10}}, {{100, 0, -10}}, {}}}, {}}, {}, 4.0 / 3, 0);
    Expect("cuts what begins behind the camera", cut.size() == 1 && Near(cut[0].from[1], -10 * 4.0 / 3) && Near(cut[0].to[1], -0.1 * 4 / 3));
    Expect("selected points look different", scene.strokes[24].color.blue != scene.strokes[27].color.blue);
    choice.axes = true;
    Expect("axes", Build(path, choice).strokes.size() == 30 + 6);
    choice.axes = false, choice.cameras = true;
    Expect("cameras", Build(path, choice).strokes.size() == 30 + 16);
    choice.cameras = false, choice.numbers = 24;
    const auto numbered = Project(Build(path, choice), {}, 2, 24);
    lines = Project(scene, {}, 2, 0);
    Expect("numbers", numbered.size() == lines.size() + 2 + 5);
    double low = 9, high = -9;
    for (size_t i = lines.size(); i < numbered.size(); i++)
        for (double y : {numbered[i].from[1], numbered[i].to[1]}) low = std::min(low, y), high = std::max(high, y);
    Expect("numbers have the chosen height", Near((high - low) * 540, 24));
    path.points.pop_back();
    Expect("one point alone", Build(path, choice).strokes.size() == 3 && Build({}, choice).strokes.empty());
}

int main() {
    Usual();
    Settings();
    Smooth();
    Tilted();
    Stored();
    Drawn();
    return g_failed != 0;
}
