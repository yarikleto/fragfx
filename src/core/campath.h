// Camera paths: smooth movement through stored views. fragfx-core uses the same code, so nothing here may need the game.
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
    double tick = 0; // of the demo, can lie between two
    View view;
    bool selected = false;
};

enum Part { kPosition, kAngles, kFov, kParts };
constexpr double kMostTicks = 1e9;
constexpr const char *kPartNames[kParts] = {"position", "angles", "fov"};

struct Path {
    std::vector<Point> points;
    bool straight[kParts] = {};
    bool hold = true;  // stay at the first and last point outside the path
    double offset = 0; // how many ticks the points have been shifted, so that it can be taken back
};

constexpr size_t kMinPoints = 2;
constexpr double kMinFov = 1, kMaxFov = 170;

// Before the first and after the last point it is that point's view. Needs at least one point, sorted by tick.
View Evaluate(const Path &path, double tick);
bool Reaches(const Path &path, double tick); // false where the path leaves the view to the game

// Empty if everything is right, otherwise the problem.
std::string Check(const View &view);
std::string Check(const std::vector<Point> &points, size_t least = kMinPoints);

} // namespace campath
