// Camera paths: smooth movement through stored views, and their files. No game or platform dependencies.
#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace campath {

struct View {
    double position[3] = {0, 0, 0};
    double angles[3] = {0, 0, 0}; // pitch (down is positive), yaw, roll in degrees, as in the game
    double fov = 90;
};

struct Point {
    int tick = 0;
    View view;
};

constexpr size_t kMinPoints = 2;
constexpr double kMinFov = 1, kMaxFov = 170;

// The view at a demo tick, which may lie between two ticks. Before the first and after the last point it is
// that point's view. Needs at least one point, sorted by tick.
View Evaluate(const std::vector<Point> &points, double tick);

// Empty if the points can be played, otherwise the problem. fragfx-core uses the same code.
std::string Check(const std::vector<Point> &points, size_t least = kMinPoints);

// Numbers are written so that reading them gives exactly the same values.
std::string ToJson(const std::vector<Point> &points);
bool FromJson(const std::string &text, std::vector<Point> &points, std::string &error, size_t least = kMinPoints);

} // namespace campath
