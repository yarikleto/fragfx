// Transparency, colors and distances from made-up pictures.
#include "../src/core/cutout.h"
#include "../src/core/layerpictures.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace cutout;

static int g_failed = 0;
static void Expect(const std::string &name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name.c_str());
    g_failed += !ok;
}
static bool Near(double a, double b, double most) { return std::fabs(a - b) <= most; }

struct Color {
    double b, g, r;
};
static void Add(Bgra &picture, Color c) {
    for (double value : {c.b, c.g, c.r, 255.0}) picture.push_back(uint8_t(std::lround(value)));
}
static Color Mix(Color over, double share, Color under) {
    return {over.b * share + under.b * (1 - share), over.g * share + under.g * (1 - share), over.r * share + under.r * (1 - share)};
}
static void Draw(Both &both, Color c, double share) { Add(both.black, Mix(c, share, {0, 0, 0})), Add(both.white, Mix(c, share, {255, 255, 255})); }

struct Scene {
    Figures figures;
    Bgra clean, world;
    void Pixel(Color wall, Color player, double shape, double smoke, double weapon) {
        const Color grey{128, 128, 128}, metal{40, 44, 60};
        Draw(figures.players, player, shape);
        Draw(figures.effects, grey, smoke);
        Draw(figures.weapon, metal, weapon);
        Add(world, Mix(grey, smoke, wall));
        Add(clean, Mix(metal, weapon, Mix(grey, smoke, Mix(player, shape, wall))));
    }
};

static int WorstOver(const Straight &cut, const Bgra &world, const Bgra &clean) {
    double worst = 0;
    for (size_t at = 0; at < cut.size(); at += 4)
        for (size_t c = 0; c < 3; c++) {
            const double share = cut[at + 3] / 65535.0;
            worst = std::max(worst, std::fabs(cut[at + 2 - c] / 257.0 * share + world[at + c] * (1 - share) - clean[at + c]));
        }
    return int(std::ceil(worst - 0.01));
}

static layers::List Layers(std::initializer_list<const char *> lines) {
    layers::List list;
    std::string error;
    for (const char *line : lines)
        if (!layers::Read(list, line, error)) Expect(line + (": " + error), false);
    return list;
}
// Has only the pictures of the plan, as in the game when the layers change before the next frame.
static passes::Frame FrameFor(const layers::List &list) {
    passes::Frame f;
    f.plan = layers::MakePlan(list);
    f.width = 8, f.height = 6, f.nearest = 7, f.farthest = 9000;
    static unsigned long long number = 0;
    f.number = ++number;
    const Bgra picture(8 * 6 * 4, 90);
    const std::vector<float> depth(8 * 6, 0.5f);
    const Both both{Bgra(picture.size(), 0), Bgra(picture.size(), 200)};
    for (const layers::Scene &s : f.plan.scenes) {
        passes::Pictures p;
        for (auto &[wanted, into] : {std::pair{s.usual, &p.usual}, {s.clean, &p.clean}, {s.withoutWeapon, &p.withoutWeapon}, {s.withoutWeaponHud, &p.withoutWeaponHud}, {s.world, &p.world}, {s.worldHud, &p.worldHud}})
            if (wanted) *into = picture;
        for (auto &[wanted, into] : {std::pair{s.depth, &p.depth}, {s.depthWithoutWeapon, &p.depthWithoutWeapon}, {s.worldDepth, &p.worldDepth}})
            if (wanted) *into = depth;
        if (s.players) p.figures = {both, both, both};
        if (s.hud) p.hud = both;
        f.scenes.push_back(p);
    }
    return f;
}

static void ChangedLayers() {
    const std::vector<layers::List> kLists = {
        Layers({"clean"}), Layers({"clean weapon=off"}), Layers({"clean hud=on"}), Layers({"clean hud=on weapon=off"}), Layers({"world"}), Layers({"world hud=on"}),
        Layers({"players"}), Layers({"players weapon=off"}), Layers({"players background=green"}), Layers({"hud"}), Layers({"hud background=black"}), Layers({"mask"}),
        Layers({"depth"}), Layers({"depth weapon=off"}), Layers({"world-depth"}), Layers({"players-depth"}), Layers({"players-depth weapon=off"}),
        Layers({"mask", "clean"}), Layers({"clean", "world", "players", "hud", "mask", "depth"}),
        Layers({"clean [part=map look=hide]"}), Layers({"clean bloom=off"}), Layers({"players [player=watched] [part=players look=cover]"}), Layers({"players [part=map look=hide]"}),
        Layers({"mask [part=map look=hide]", "players-depth [part=map look=hide]", "world-depth [part=map look=hide]"})};
    int fits = 0, lacks = 0;
    bool right = true;
    for (const layers::List &before : kLists)
        for (const layers::List &after : kLists) {
            const passes::Frame frame = FrameFor(before);
            if (!frame.plan.Has(layers::MakePlan(after))) {
                lacks++;
                continue;
            }
            fits++;
            right &= layerpictures::ForWindow(after, frame).size() == 8 * 6 * 4;
            for (const layers::Layer &layer : after) right &= layerpictures::ForFile(layer, frame).size > 0;
        }
    Expect("a frame that fits has every picture: " + std::to_string(fits) + " fit, " + std::to_string(lacks) + " do not", right && fits > 40 && lacks > 200);
    for (const auto &[before, after] : {std::pair{"mask", "players"}, {"players", "players weapon=off"}, {"depth", "players-depth"}, {"clean", "clean hud=on"}, {"world", "world-depth"}, {"clean", "clean bloom=off"}, {"clean [look=hide]", "clean [look=cover]"}})
        Expect(std::string("a frame for ") + before + " is not one for " + after, !FrameFor(Layers({before})).plan.Has(layers::MakePlan(Layers({after}))));
}

int main() {
    ChangedLayers();
    const Color wall{90, 120, 150}, shirt{200, 30, 10};
    Scene s;
    s.Pixel(wall, shirt, 1, 0, 0);
    s.Pixel(wall, shirt, 0.5, 0, 0);
    s.Pixel(wall, shirt, 0, 0, 0);
    s.Pixel(wall, shirt, 1, 0.75, 0);
    s.Pixel(wall, shirt, 1, 1, 0);
    s.Pixel(wall, shirt, 1, 0.5, 1);
    s.Pixel(wall, shirt, 0.7, 0, 0);
    s.Pixel(wall, shirt, 0.3, 0, 0);
    const Shades coverage = Coverage(s.figures, true), bare = Coverage(s.figures, false);
    Expect("a player covers everything", coverage[0] == 65535);
    Expect("half an edge", Near(coverage[1] / 65535.0, 0.5, 0.003));
    Expect("nothing", coverage[2] == 0);
    Expect("smoke in front lets a quarter through", Near(coverage[3] / 65535.0, 0.25, 0.003));
    Expect("thick smoke hides a player", coverage[4] == 0);
    Expect("smoke is never in front of the held weapon", coverage[5] == 65535);
    Expect("without the weapon", Near(bare[5] / 65535.0, 0.5, 0.003));

    const Straight cut = CutPlayers(coverage, s.clean, s.world);
    Expect("players over world give the clean picture", WorstOver(cut, s.world, s.clean) <= 1);
    Expect("colors are not darkened", Near(cut[4] / 257.0, shirt.r, 2) && Near(cut[5] / 257.0, shirt.g, 2) && Near(cut[6] / 257.0, shirt.b, 2));
    Expect("no color without a player", !cut[8] && !cut[9] && !cut[10] && !cut[11]);

    Bgra clean = s.world, world = s.world;
    clean[8] = uint8_t(world[8] + 40), clean[4] = uint8_t(world[4] - 60), clean[0] = uint8_t(world[0] + 2);
    const Straight glow = CutPlayers(Shades(coverage.size()), clean, world);
    Expect("light and shadow around players are explained", WorstOver(glow, world, clean) <= 2 && glow[7] && glow[11] && glow[7] < 65535 && glow[11] < 65535);
    Expect("two steps are nothing", !glow[3]);

    Straight premultiplied = cut;
    Premultiply(premultiplied);
    Expect("premultiplied", Near(premultiplied[4], cut[4] * (cut[7] / 65535.0), 40) && premultiplied[7] == cut[7] && premultiplied[0] == cut[0]);
    const Bgra green = PutOver(cut, layers::Background::Green), black = PutOver(cut, layers::Background::Black), white = PutOver(cut, layers::Background::White);
    Expect("green behind", green[8] == 0 && green[9] == 255 && green[10] == 0 && green[0] == s.clean[0] && green[2] == s.clean[2]);
    Expect("black behind", black[8] == 0 && black[9] == 0 && black[10] == 0 && Near(black[4], shirt.b / 2, 2));
    Expect("white behind", white[8] == 255 && white[9] == 255 && white[10] == 255 && Near(white[4], shirt.b / 2 + 127.5, 2));

    Both letters;
    Draw(letters, {255, 255, 255}, 1), Draw(letters, {0, 0, 0}, 0.4), Draw(letters, {10, 200, 90}, 0.5), Draw(letters, shirt, 0);
    const Straight hud = CutHud(letters);
    Expect("white letters stay white", hud[0] == 65535 && hud[3] == 65535);
    Expect("their shadow is black", !hud[4] && !hud[5] && !hud[6] && Near(hud[7] / 65535.0, 0.4, 0.003));
    Expect("a colored panel", Near(hud[8] / 257.0, 90, 2) && Near(hud[9] / 257.0, 200, 2) && Near(hud[10] / 257.0, 10, 2) && Near(hud[11] / 65535.0, 0.5, 0.003));
    Expect("nothing around it", !hud[12] && !hud[15]);

    const double nearest = 7, farthest = 28378;
    std::vector<float> depth;
    for (double distance : {7.0, 100.0, 1000.0, 3000.0, 28378.0}) depth.push_back(float((farthest - nearest * farthest / distance) / (farthest - nearest)));
    const Distances distances = ToDistances(depth, nearest, farthest);
    Expect("distances", Near(distances[0], 7, 0.01) && Near(distances[1], 100, 0.1) && Near(distances[2], 1000, 10) && Near(distances[3], 3000, 30) && Near(distances[4], 28378, 300));
    layers::Layer layer{};
    layer.kind = layers::Kind::Depth, layer.near = 10, layer.far = 1000;
    const Distances places = {5, 10, 100, 505, 1000, 2000};
    for (const auto &[curve, name, middle, late] : {std::tuple{layers::Curve::Linear, "linear", 90 / 990.0, 0.5}, {layers::Curve::Log, "log", 0.5, std::log(50.5) / std::log(100)}, {layers::Curve::Inverse, "inverse", (0.1 - 0.01) / (0.1 - 0.001), (0.1 - 1 / 505.0) / (0.1 - 0.001)}}) {
        layer.curve = curve;
        const Shades shades = ToShades(places, layer);
        Expect(name, !shades[0] && !shades[1] && shades[4] == 65535 && shades[5] == 65535 && Near(shades[2] / 65535.0, middle, 0.0001) && Near(shades[3] / 65535.0, late, 0.0001));
    }
    Shades levels = {0, 32768, 65535};
    ToVideoLevels(levels);
    Expect("video levels", levels == Shades({64, 502, 940}));
    Distances players(8, 200);
    KeepPlayers(players, s.figures, true, farthest);
    Expect("only players keep their distance", players[0] == 200 && players[2] > 20000 && players[3] == 200 && players[4] > 20000 && players[5] == 200);
    Expect("at an edge, what covers most of the pixel counts", players[6] == 200 && players[7] > 20000);
    return g_failed != 0;
}
