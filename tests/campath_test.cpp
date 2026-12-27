// Tests the path calculation and path files. tests/render_test.py uses the same files in tests/paths.
#include "../src/core/campath.h"
#include "../src/core/pathedit.h"
#include "../src/core/pathfile.h"
#include "../src/core/text.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>

using namespace campath;
using pathfile::FromJson;
using pathfile::ToJson;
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
static Path Through(std::vector<Point> points) {
    Path path;
    path.points = std::move(points);
    return path;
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

static bool Near(double a, double b, double by = 1e-9) { return std::fabs(a - b) <= by; }
static bool Same(const View &a, const View &b, double by) {
    bool same = Near(a.fov, b.fov, by);
    for (int i = 0; i < 3; i++) same &= Near(a.position[i], b.position[i], by) && Turned(a.angles[i], b.angles[i]) <= by;
    return same;
}

// These views were computed by version 0.9.0.
static void OldMovement() {
    const Path path = Through({At(1000, 0, 0, 0, 0, 350, 0, 90), At(1100, 100, 50, 10, 20, 10, 15, 60),
                               At(1900, 900, -300, 200, -30, 100, -20, 100), At(2000, 950, -320, 210, 5, 200, 0, 90)});
    const struct { double tick; View view; } old[] = {
        {1040.4, {{40.400000000000084, 21.213299333333381, 3.8913827644444532}, {8.9807743554891584, -2.6073179866551732, 5.2369102033528225}, 77.501701582222196}},
        {1500, {{544.44444444444446, -62.777777777777786, 105}, {-19.117391812473336, 151.05805003703261, 45.524859335301521}, 62.222222222222221}},
        {1985.25, {{942.72804001736108, -317.09894400824658, 208.55333600477431}, {2.9048875316601737, -175.37031741657975, -6.5231147384282471}, 91.50591200520833}},
    };
    bool same = true;
    for (const auto &o : old) same &= Same(Evaluate(path, o.tick), o.view, 1e-11);
    Expect("moves as in version 0.9.0", same);
}

static void Straight() {
    Path path = Through({At(0, 0, 0, 0, 0, 0, 0, 90), At(100, 100, 100, 0, 0, 80, 0, 50), At(300, 100, 0, 0, 0, 0, 0, 90)});
    const View curved = Evaluate(path, 30);
    for (int part = 0; part < kParts; part++) {
        Path one = path;
        one.straight[part] = true;
        const View v = Evaluate(one, 30);
        const bool right = part == kPosition ? Near(v.position[0], 30) && Near(v.position[1], 30) : part == kAngles ? Near(v.angles[1], 24) : Near(v.fov, 78);
        Expect(("only straight: " + std::string(kPartNames[part])).c_str(),
               right && (v.position[1] == curved.position[1]) == (part != kPosition) && (v.angles[1] == curved.angles[1]) == (part != kAngles) &&
                   (v.fov == curved.fov) == (part != kFov));
    }
    std::fill(path.straight, path.straight + kParts, true);
    const View v = Evaluate(path, 200);
    Expect("all straight", Near(v.position[1], 50) && Near(v.angles[1], 40) && Near(v.fov, 70));
    Expect("exact at a point", Same(Evaluate(path, 100), path.points[1].view, 0));
    Expect("reaches everywhere", Reaches(path, -5) && Reaches(path, 999));
    path.hold = false;
    Expect("leaves the path at its ends", !Reaches(path, -0.1) && Reaches(path, 0) && Reaches(path, 300) && !Reaches(path, 300.1));
}

static void Settings() {
    Path path = Through({At(1, 0, 0, 0, 0, 0, 0, 90), At(2, 1, 0, 0, 0, 0, 0, 90)}), back;
    std::string error, text = ToJson(path);
    Expect("a plain path has no new settings", text.find("smooth") == std::string::npos && text.find("hold") == std::string::npos &&
                                                    text.find("offset") == std::string::npos && text.find("selected") == std::string::npos);
    path.points[0].tick = 1.1, path.points[1].selected = true;
    path.straight[kAngles] = true, path.hold = false, path.offset = -12.7;
    Expect("settings survive a file", FromJson(ToJson(path), back, error) && back.points[0].tick == 1.1 && back.points[1].selected &&
                                          !back.points[0].selected && !back.straight[kPosition] && back.straight[kAngles] && !back.straight[kFov] &&
                                          !back.hold && back.offset == -12.7);
    const std::string points = "{\"points\": [], ";
    for (const char *bad : {"\"smooth\": {\"position\": \"bent\"}}", "\"smooth\": {\"x\": \"line\"}}", "\"hold\": 1}", "\"offset\": \"2\"}", "\"other\": 1}"})
        Expect(bad, !FromJson(points + bad, back, error, 0) && !error.empty());
}

static void Xml() {
    const pathfile::Clock clock{583.5703125, 128};
    const std::string begin = "<?xml version=\"1.0\"?>\n<!-- <a> --><campath", end = "</points></campath>";
    Path path;
    std::string error;
    auto read = [&](const std::string &text) { return pathfile::FromXml(text, clock, path, error); };
    Expect("reads a path of HLAE", read(begin + " positionInterp=\"linear\" rotationInterp=\"sCubic\" offset=\"0.5\" hold=\"\"><points>\n\t"
                                                "<p t=\"585.5703125\" x=\"4\" y=\"5\" z=\"6\" fov=\"70\" rx=\"3\" ry=\"1\" rz=\"2\"/>"
                                                "<p t='584.5703125' x='1' y='2' z='3' fov='90' rx='0' ry='0' rz='0' qw='0.7071067811865476' qx='0' qy='0' "
                                                "qz='0.7071067811865476' selected=''></p>" + end) &&
                                       path.points.size() == 2 && path.points[0].tick == 192 && path.points[1].tick == 320 && path.offset == 64 &&
                                       path.hold && path.straight[kPosition] && !path.straight[kAngles] && !path.straight[kFov] &&
                                       Same(path.points[0].view, {{1, 2, 3}, {0, 90, 0}, 90}, 1e-9) && Same(path.points[1].view, {{4, 5, 6}, {1, 2, 3}, 70}, 1e-9) &&
                                       path.points[0].selected && !path.points[1].selected);
    const std::string p = "<p t=\"600\"/><p t=\"601\"/>";
    Expect("usual values", read(begin + "><points>" + p + end) && !path.hold && path.offset == 0 && path.points[0].view.fov == 90);

    Path full = Through({At(100, 0.1, -2000.25, 3, -88, 179, 40, 33.3), At(228, 5, 6, 7, 10, -170, -5, 90)}), back;
    full.points[1].tick = 228.5, full.points[1].selected = true;
    full.straight[kFov] = true, full.hold = false, full.offset = 33;
    const std::string xml = pathfile::ToXml(full, clock);
    Expect("XML is recognized", pathfile::IsXml(xml) && pathfile::IsXml("\xef\xbb\xbf <campath/>") && !pathfile::IsXml(ToJson(full)) && !pathfile::IsXml(""));
    Expect("comes back from XML", pathfile::FromXml(xml, clock, back, error) && Near(back.points[0].tick, 100, 1e-6) && Near(back.points[1].tick, 228.5, 1e-6) &&
                                      Same(back.points[0].view, full.points[0].view, 1e-6) && Same(back.points[1].view, full.points[1].view, 1e-6) &&
                                      back.points[1].selected && back.straight[kFov] && !back.straight[kPosition] && !back.hold && Near(back.offset, 33, 1e-6));
    const struct { std::string text; const char *problem; } damaged[] = {
        {begin + "><points>" + p, "not valid XML"},
        {begin + "><points><p t=\"600\" x=4/></points></campath>", "not valid XML"},
        {begin + "><points>" + p + "</campath></points>", "not valid XML"},
        {"<mirvInput><states/></mirvInput>", "not a camera path of HLAE"},
        {begin + "><points><p t=\"600\"/>" + end, "at least two points"},
        {begin + "><points><p t=\"600\"/><p t=\"600\"/>" + end, "point 2: ticks must increase"},
        {begin + "><points><p t=\"600\"/><p t=\"601\" x=\"left\"/>" + end, "point 2: x must be a number"},
        {begin + "><points><p t=\"5\"/><p t=\"601\"/>" + end, "before this demo"},
        {begin + "><points><p t=\"600\" qw=\"0\" qx=\"0\" qy=\"0\" qz=\"0\"/>" + end, "no rotation"},
        {begin + "><points><p t=\"600\"/><p t=\"601\" fov=\"500\"/>" + end, "point 2: fov must be"},
    };
    for (const auto &d : damaged) {
        const bool ok = pathfile::FromXml(d.text, clock, back, error);
        Expect(d.problem, !ok && error.find(d.problem) != std::string::npos && back.points.size() == 2 && back.points[1].selected);
    }
}

static void ViewFiles() {
    pathfile::Views views{{"A site & \xd0\xb1", {{1.5, 2, 3}, {4, 5, 6}, 70}}, {"b", {{0, 0, 0}, {0, 0, 0}, 90}}}, back;
    std::string error;
    auto same = [&] { return back.size() == 2 && Same(back["A site & \xd0\xb1"], views["A site & \xd0\xb1"], 1e-9); };
    Expect("views survive a file", FromJson(ToJson(views), back, error) && same());
    back.clear();
    Expect("views survive a file for HLAE", pathfile::FromXml(pathfile::ToXml(views), back, error) && same());
    Expect("reads views of HLAE", pathfile::FromXml("<mirvInput><states><s name=\"x\" x=\"1\" y=\"2\" z=\"3\" rx=\"4\" ry=\"5\" rz=\"6\" fov=\"7\"/></states></mirvInput>",
                                                    back, error) && back.size() == 1 && Same(back["x"], {{1, 2, 3}, {5, 6, 4}, 7}, 1e-9));
    for (const char *bad : {"<campath></campath>", "<mirvInput>", "<mirvInput><states><s name=\"x\" fov=\"0\"/></states></mirvInput>"})
        Expect(bad, !pathfile::FromXml(bad, back, error) && back.size() == 1);
    Expect("refuses damaged views", !FromJson("{\"views\": {\"a\": {\"fov\": 90}}}", back, error) && error == "view a: position is missing" &&
                                        !FromJson("{\"points\": []}", back, error) && back.size() == 1);
}

static std::string Do(Path &path, const std::string &line, std::string *said = nullptr) {
    pathedit::Now now{1000, 100, {{7, 8, 9}, {10, 20, 30}, 55}};
    std::string news;
    const std::string problem = pathedit::Run(path, text::Words(line), now, news);
    if (said) *said = news;
    return problem;
}
static std::string Chosen(const Path &path) {
    std::string all;
    for (const Point &p : path.points) all += p.selected ? 'x' : '-';
    return all;
}
static Path Four() { return Through({At(900, 0, 0, 0, 0, 0, 0, 90), At(1000, 100, 0, 0, 0, 0, 0, 80), At(1100, 100, 100, 0, 0, 90, 0, 70), At(1200, 0, 100, 40, 0, 180, 0, 60)}); }

static void Select() {
    const struct { const char *line, *chosen; } right[] = {
        {"select all", "xxxx"}, {"select points 2", "-x--"}, {"select add points 4 3", "-xxx"}, {"select invert", "x---"}, {"select none", "----"},
        {"select from now-0.5 to now+1", "-xx-"}, {"select from 1200 to 1100", "--xx"}, {"select from now count 2", "-xx-"},
        {"select add from 0 count 1", "xxx-"}, {"select points 1 4", "xxxx"},
    };
    Path path = Four();
    for (const auto &r : right) Expect(r.line, Do(path, r.line).empty() && Chosen(path) == r.chosen);
    std::string said;
    Do(path, "select points 2 3", &said);
    Expect("says how many", said == "2 of 4 points selected");
    for (const char *wrong : {"select", "select some", "select points", "select points x", "select points 1.5", "select points 0", "select points 5", "select points 2 9",
                              "select from now to", "select from then to now", "select from 1201 to 1300", "select from now+9 count 1", "select from now count 0",
                              "select add", "select from now+x to 5", "select points 1 2 3"})
        Expect(wrong, !Do(path, wrong).empty() && Chosen(path) == "-xx-");
    Expect("clear deletes the selection", Do(path, "clear").empty() && path.points.size() == 2 && path.points[1].tick == 1200);
    path.offset = 5;
    Expect("clear deletes everything", Do(path, "clear").empty() && path.points.empty() && path.offset == 0);
    Expect("nothing to select", Do(path, "select all") == "the path has no points.");
    Expect("settings need no points", Do(path, "hold off").empty() && !path.hold && Do(path, "smooth fov line").empty() && path.straight[kFov]);
}

static std::vector<double> Times(const Path &path) {
    std::vector<double> ticks;
    for (const Point &p : path.points) ticks.push_back(p.tick);
    return ticks;
}

static void Edit() {
    using Ticks = std::vector<double>;
    const struct { const char *name, *select, *line; Ticks ticks; } times[] = {
        {"move all to now", "", "move now", {1000, 1100, 1200, 1300}},
        {"move all to a tick", "", "move 50.5", {50.5, 150.5, 250.5, 350.5}},
        {"move two by seconds", "select points 3 4", "move +2.5", {900, 1000, 1350, 1450}},
        {"move one past others", "select points 1", "move +1.5", {1000, 1050, 1100, 1200}},
        {"move back", "", "move -9", {0, 100, 200, 300}},
        {"length of all", "", "length 1", {900, 900 + 100.0 / 3, 900 + 200.0 / 3, 1000}},
        {"length of two", "select points 2 3", "length 1.5", {900, 1000, 1150, 1200}},
        {"shift to now", "", "offset now", {1000, 1100, 1200, 1300}},
        {"shift the third point to now", "", "offset now#3-0.5", {750, 850, 950, 1050}},
        {"shift ignores the selection", "select points 1", "offset +1", {1000, 1100, 1200, 1300}},
    };
    for (const auto &t : times) {
        Path path = Four();
        if (*t.select) Do(path, t.select);
        bool ok = Do(path, t.line).empty();
        const Ticks ticks = Times(path);
        for (size_t i = 0; i < 4; i++) ok &= Near(ticks[i], t.ticks[i]);
        Expect(t.name, ok);
    }
    Path path = Four();
    Expect("shifts add up and can be taken back", Do(path, "offset +2").empty() && Do(path, "offset -0.5").empty() && path.offset == 150 &&
                                                      Do(path, "offset none").empty() && Times(path) == Times(Four()) && path.offset == 0);

    path = Four();
    Expect("only the height", Do(path, "place * * 100").empty() && path.points[0].view.position[2] == 80 && path.points[3].view.position[2] == 120 && path.points[1].view.position[0] == 100);
    path = Four();
    Do(path, "select points 1");
    Expect("place here", Do(path, "place here").empty() && path.points[0].view.position[1] == 8 && path.points[1].view.position[0] == 100);
    Expect("angles here", Do(path, "angles here").empty() && path.points[0].view.angles[2] == 30 && path.points[2].view.angles[1] == 90);
    Expect("one angle", Do(path, "angles * 45 *").empty() && Same(path.points[0].view, {{7, 8, 9}, {10, 45, 30}, 90}, 0));
    Expect("fov", Do(path, "fov 33").empty() && path.points[0].view.fov == 33 && Do(path, "fov here").empty() && path.points[0].view.fov == 55 && path.points[1].view.fov == 80);

    path = Four();
    Do(path, "turn 0 90 0");
    Expect("turns to the left around the middle", Same(path.points[0].view, {{100, 0, 0}, {0, 90, 0}, 90}, 1e-9) && Same(path.points[1].view, {{100, 100, 0}, {0, 90, 0}, 80}, 1e-9) &&
                                                      Same(path.points[3].view, {{0, 0, 40}, {0, 270, 0}, 60}, 1e-9));
    path = Four();
    Do(path, "anchor 2 here");
    Expect("a point comes to the current view", Same(path.points[1].view, {{7, 8, 9}, {10, 20, 30}, 80}, 1e-9) && Near(Distance(path.points[0].view, path.points[3].view), std::hypot(100, 40)));
    path = Four();
    Expect("one view to another", Do(path, "anchor 0 0 0 0 0 0 10 20 30 0 90 0").empty() && Same(path.points[1].view, {{10, 120, 30}, {0, 90, 0}, 80}, 1e-9));

    for (const char *wrong : {"move", "move soon", "move +", "move -100", "move now 1", "length", "length 0", "length x", "place", "place 1 2", "place 1 2 x", "place * * 99999",
                              "angles 1 2", "angles 1 2 999", "fov", "fov 0", "fov 171", "fov x", "turn 1 2", "turn 1 * 3", "anchor", "anchor 9 here", "anchor 1", "anchor x here",
                              "anchor 1 2 3 here", "anchor 1 2 3 4 5 6 7 8", "offset", "offset now#9", "offset now#", "offset 5", "offset -100", "smooth", "smooth roll line",
                              "smooth fov bent", "hold", "hold maybe", "clear 3"}) {
        path = Four();
        const std::string before = ToJson(path), problem = Do(path, wrong);
        Expect(wrong, !problem.empty() && ToJson(path) == before);
    }
    path = Four();
    Do(path, "select points 1");
    Expect("names points at the same time", Do(path, "move +1") == "points 1 and 2 would be at the same time.");
    Do(path, "select points 3");
    Expect("a length needs two points", Do(path, "length 1") == "a length needs at least two points.");
    Expect("knows its verbs", pathedit::Knows("anchor") && !pathedit::Knows("draw"));
}

static void StraightDown() {
    for (double pitch : {90.0, -90.0})
        for (double yaw : {40.0, 123.4, -170.0}) {
            const std::string name = "pitch " + std::to_string(int(pitch)) + ", yaw " + std::to_string(int(yaw));
            const View view{{0, 0, 0}, {pitch, yaw, 0}, 90};
            Path path;
            path.points = {{100, view}, {200, view}, {300, view}};
            for (bool straight : {false, true}) {
                path.straight[kAngles] = straight;
                Expect((name + ": stays between the points").c_str(), Same(Evaluate(path, 150), view, 1e-6));
            }
            std::string said;
            const bool turned = pathedit::Run(path, {"turn", "0", "90", "0"}, {0, 128, {}}, said).empty();
            Expect((name + ": turns").c_str(), turned && Same(path.points[1].view, View{{0, 0, 0}, {pitch, yaw + 90, 0}, 90}, 1e-6));
            const View wanted{{5, 6, 7}, {pitch, yaw - 30, 0}, 90};
            const bool fits = pathedit::Run(path, {"anchor", "1", "here"}, {0, 128, wanted}, said).empty();
            Expect((name + ": fits another view").c_str(), fits && Same(path.points[2].view, wanted, 1e-6));
        }
}

static void Limits() {
    Path path;
    path.points = {{100, {{0, 0, 0}, {0, 0, 0}, 90}}};
    std::string said;
    for (const char *far : {"99999999999", "+1e308"})
        Expect((std::string("refuses to move to ") + far).c_str(), !pathedit::Run(path, {"move", far}, {0, 128, {}}, said).empty() && path.points[0].tick == 100);
    Expect("no-break bytes do not end a word", text::Words("add \xd0\xa0\xd0\xb0 b").size() == 3);
}

int main() {
    // Unevenly spaced in time, with a direction change across north and roll.
    Path path = Through({At(1000, 0, 0, 0, 0, 350, 0, 90), At(1100, 100, 50, 10, 20, 10, 15, 60),
                               At(1900, 900, -300, 200, -30, 100, -20, 100), At(2000, 950, -320, 210, 5, 200, 0, 90)});
    bool exact = true, close = true;
    for (auto &p : path.points) {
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
    for (size_t i = 1; i + 1 < path.points.size(); i++) {
        View a = Evaluate(path, path.points[i].tick - d), m = Evaluate(path, path.points[i].tick), b = Evaluate(path, path.points[i].tick + d);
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

    const Path north = Through({At(0, 0, 0, 0, 0, 350, 0, 90), At(100, 100, 0, 0, 0, 10, 0, 50)});
    bool shorter = true, linear = true;
    for (int t = 0; t <= 100; t++) {
        View v = Evaluate(north, t);
        shorter &= Turned(v.angles[1], 350 + 0.2 * t) < 1e-6 && Turned(v.angles[0], 0) + Turned(v.angles[2], 0) < 1e-6;
        linear &= std::fabs(v.position[0] - t) < 1e-9 && std::fabs(v.fov - (90 - 0.4 * t)) < 1e-9;
    }
    Expect("turns across north the short way", shorter);
    Expect("two points give even movement", linear);

    // Points on a straight line at constant speed stay there, however uneven their spacing is.
    const Path line = Through({At(0, 0, 0, 0, 0, 0, 0, 90), At(10, 10, 0, 0, 0, 1, 0, 90), At(500, 500, 0, 0, 0, 50, 0, 90),
                               At(520, 520, 0, 0, 0, 52, 0, 90)});
    bool even = true;
    for (double t = 0; t <= 520; t += 0.5) {
        View v = Evaluate(line, t);
        even &= std::fabs(v.position[0] - t) < 1e-6 && Turned(v.angles[1], t / 10) < 1e-6;
    }
    Expect("uneven spacing keeps an even speed", even);

    View before = Evaluate(path, -5), after = Evaluate(path, 99999);
    Expect("stays at the ends", !memcmp(&before, &path.points.front().view, sizeof before) && !memcmp(&after, &path.points.back().view, sizeof after));

    Path back;
    std::string error;
    path.points[1].view.position[0] = 1.0 / 3;
    path.points[2].view.angles[1] = float(100.1);
    bool same = FromJson(ToJson(path), back, error) && back.points.size() == path.points.size();
    for (double t = 990; same && t < 2010; t += 0.37) {
        View a = Evaluate(path, t), b = Evaluate(back, t);
        same = !memcmp(&a, &b, sizeof a);
    }
    Expect("a saved and loaded path is identical", same);

    const Path one = Through({path.points[0]});
    Expect("a path that is being edited can have fewer points", FromJson(ToJson(one), back, error, 0) && back.points.size() == 1 &&
                                                                    FromJson(ToJson(Path{}), back, error, 0) && back.points.empty() &&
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
    OldMovement();
    Straight();
    Settings();
    Xml();
    ViewFiles();
    Select();
    Edit();
    StraightDown();
    Limits();
    return g_failed != 0;
}
