// Turns a camera path into lines on the picture. Needs nothing of the game.
#pragma once
#include "campath.h"
#include <vector>

namespace pathdraw {

struct Choice {
    bool on = false, axes = false, cameras = true;
    double numbers = 24; // their height in a picture that is 1080 pixels high, 0 for none
};
constexpr double kMinNumbers = 8, kMaxNumbers = 200;

struct Color {
    float red, green, blue;
};
// From -1 to 1 across the picture, up is positive.
struct Line {
    double from[2], to[2];
    Color color;
};

struct Spot {
    double at[3];
};
struct Stroke {
    Spot from, to;
    Color color;
};
struct Label {
    Spot at;
    int number;
    Color color;
};
// What is drawn, in the map. It only changes with the path or the choice.
struct Scene {
    std::vector<Stroke> strokes;
    std::vector<Label> labels;
};
Scene Build(const campath::Path &path, const Choice &choice);
// `aspect` is the width of the picture divided by its height.
std::vector<Line> Project(const Scene &scene, const campath::View &view, double aspect, double numbers);

} // namespace pathdraw
