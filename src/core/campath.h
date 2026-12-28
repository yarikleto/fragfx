#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace campath {

struct View {
    double position[3] = {0, 0, 0};
    double angles[3] = {0, 0, 0};
    double fov = 90;
};

struct Point {
    double tick = 0;
    View view;
    bool selected = false;
};

enum Part { kPosition, kAngles, kFov, kParts };
constexpr double kMostTicks = 1e9;
constexpr const char *kPartNames[kParts] = {"position", "angles", "fov"};

struct Path {
    std::vector<Point> points;
    bool straight[kParts] = {};
    bool hold = true;
    double offset = 0;
};

constexpr size_t kMinPoints = 2;
constexpr double kMinFov = 1, kMaxFov = 170;

View Evaluate(const Path &path, double tick);
bool Reaches(const Path &path, double tick);

std::string Check(const View &view);
std::string Check(const std::vector<Point> &points, size_t least = kMinPoints);

}
