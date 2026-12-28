#pragma once
#include "campath.h"
#include <vector>

namespace pathdraw {

struct Choice {
    bool on = false, axes = false, cameras = true;
    double numbers = 24;
};
constexpr double kMinNumbers = 8, kMaxNumbers = 200;

struct Color {
    float red, green, blue;
};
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
struct Scene {
    std::vector<Stroke> strokes;
    std::vector<Label> labels;
};
Scene Build(const campath::Path &path, const Choice &choice);
std::vector<Line> Project(const Scene &scene, const campath::View &view, double aspect, double numbers);

}
