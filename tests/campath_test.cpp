// Tests the path calculation and path files. tests/render_test.py uses the same files in tests/paths.
#include "../src/core/campath.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>

using namespace campath;
static int g_failed = 0;

static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}
static Point At(int tick, double x, double y, double z, double pitch, double yaw, double roll, double fov) {
    Point p;
    p.tick = tick;
    p.view = {{x, y, z}, {pitch, yaw, roll}, fov};
    return p;
}
static double Turned(double a, double b) { return std::fabs(std::remainder(a - b, 360)); }
static double AngleDifference(const View &a, const View &b) {
    return Turned(a.angles[0], b.angles[0]) + Turned(a.angles[1], b.angles[1]) + Turned(a.angles[2], b.angles[2]);
}
static double Distance(const View &a, const View &b) {
    return std::hypot(std::hypot(a.position[0] - b.position[0], a.position[1] - b.position[1]), a.position[2] - b.position[2]);
}
static std::string Read(const std::string &path) {
    std::ifstream in(path);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

int main() {
    // Unevenly spaced in time, with a direction change across north and roll.
    std::vector<Point> path = {At(1000, 0, 0, 0, 0, 350, 0, 90), At(1100, 100, 50, 10, 20, 10, 15, 60),
                               At(1900, 900, -300, 200, -30, 100, -20, 100), At(2000, 950, -320, 210, 5, 200, 0, 90)};
    bool exact = true, close = true;
    for (auto &p : path) {
        View v = Evaluate(path, p.tick);
        exact &= !memcmp(&v, &p.view, sizeof v);
        for (double side : {-1e-6, 1e-6}) {
            v = Evaluate(path, p.tick + side);
            close &= Distance(v, p.view) < 1e-3 && AngleDifference(v, p.view) < 1e-3 && std::fabs(v.fov - p.view.fov) < 1e-3;
        }
    }
    Expect("passes exactly through every point", exact);
    Expect("no jump next to a point", close);

    // Speed on both sides of the middle points must match, for movement, turning and zoom.
    bool smooth = true;
    const double d = 1e-3;
    for (size_t i = 1; i + 1 < path.size(); i++) {
        View a = Evaluate(path, path[i].tick - d), m = Evaluate(path, path[i].tick), b = Evaluate(path, path[i].tick + d);
        for (int k = 0; k < 3; k++) {
            smooth &= std::fabs((m.position[k] - a.position[k]) - (b.position[k] - m.position[k])) / d < 1e-2;
            smooth &= std::fabs(std::remainder(m.angles[k] - a.angles[k], 360) - std::remainder(b.angles[k] - m.angles[k], 360)) / d < 1e-2;
        }
        smooth &= std::fabs((m.fov - a.fov) - (b.fov - m.fov)) / d < 1e-2;
    }
    Expect("speed does not change suddenly at a point", smooth);

    bool moves = true;
    for (double t = 1000.4; t < 2000; t += 128.0 / 300)
        moves &= Distance(Evaluate(path, t), Evaluate(path, t - 0.4)) > 1e-4;
    Expect("moves between ticks at 300 fps", moves);

    std::vector<Point> north = {At(0, 0, 0, 0, 0, 350, 0, 90), At(100, 100, 0, 0, 0, 10, 0, 50)};
    bool shorter = true, linear = true;
    for (int t = 0; t <= 100; t++) {
        View v = Evaluate(north, t);
        shorter &= Turned(v.angles[1], 350 + 0.2 * t) < 1e-6 && Turned(v.angles[0], 0) + Turned(v.angles[2], 0) < 1e-6;
        linear &= std::fabs(v.position[0] - t) < 1e-9 && std::fabs(v.fov - (90 - 0.4 * t)) < 1e-9;
    }
    Expect("turns across north the short way", shorter);
    Expect("two points give even movement", linear);

    // Points on a straight line at constant speed stay there, however uneven their spacing is.
    std::vector<Point> line = {At(0, 0, 0, 0, 0, 0, 0, 90), At(10, 10, 0, 0, 0, 1, 0, 90), At(500, 500, 0, 0, 0, 50, 0, 90),
                               At(520, 520, 0, 0, 0, 52, 0, 90)};
    bool even = true;
    for (double t = 0; t <= 520; t += 0.5) {
        View v = Evaluate(line, t);
        even &= std::fabs(v.position[0] - t) < 1e-6 && Turned(v.angles[1], t / 10) < 1e-6;
    }
    Expect("uneven spacing keeps an even speed", even);

    View before = Evaluate(path, -5), after = Evaluate(path, 99999);
    Expect("stays at the ends", !memcmp(&before, &path.front().view, sizeof before) && !memcmp(&after, &path.back().view, sizeof after));

    std::vector<Point> back;
    std::string error;
    path[1].view.position[0] = 1.0 / 3;
    path[2].view.angles[1] = float(100.1);
    bool same = FromJson(ToJson(path), back, error) && back.size() == path.size();
    for (double t = 990; same && t < 2010; t += 0.37) {
        View a = Evaluate(path, t), b = Evaluate(back, t);
        same = !memcmp(&a, &b, sizeof a);
    }
    Expect("a saved and loaded path is identical", same);

    const std::vector<Point> one(path.begin(), path.begin() + 1);
    Expect("a path that is being edited can have fewer points", FromJson(ToJson(one), back, error, 0) && back.size() == 1 &&
                                                                    FromJson(ToJson({}), back, error, 0) && back.empty() &&
                                                                    !FromJson(ToJson(one), back, error));

    int good = 0, bad = 0;
    DIR *dir = opendir("tests/paths");
    while (dirent *entry = dir ? readdir(dir) : nullptr) {
        std::string name = entry->d_name;
        if (name.find(".json") == std::string::npos) continue;
        bool ok = FromJson(Read("tests/paths/" + name), back, error), wanted = name.rfind("bad", 0) != 0;
        (wanted ? good : bad)++;
        Expect((name + (ok ? "" : ": " + error)).c_str(), ok == wanted);
    }
    Expect("example files were found", good >= 1 && bad >= 10);
    return g_failed != 0;
}
