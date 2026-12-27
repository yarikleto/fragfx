#include "campath.h"
#include "rotation.h"

namespace campath {
namespace {

using namespace rotation;

// Speed at point i from the average speeds of the segments around it; the nearer point counts more.
template <typename Speed> auto SpeedAt(const std::vector<Point> &p, size_t i, Speed segment) {
    if (i == 0) return segment(0);
    if (i + 1 == p.size()) return segment(i - 1);
    const double before = p[i].tick - p[i - 1].tick, after = p[i + 1].tick - p[i].tick;
    return segment(i - 1) * (after / (before + after)) + segment(i) * (before / (before + after));
}

// Position and field of view: a cubic curve with the given speeds at both ends.
double Curve(const std::vector<Point> &p, size_t i, double u, double (*get)(const View &, int), int axis) {
    auto value = [&](size_t k) { return get(p[k].view, axis); };
    auto speed = [&](size_t k) { return (value(k + 1) - value(k)) / (p[k + 1].tick - p[k].tick); };
    double h = p[i + 1].tick - p[i].tick;
    double a = value(i), b = value(i + 1), va = SpeedAt(p, i, speed) * h, vb = SpeedAt(p, i + 1, speed) * h;
    double u2 = u * u, u3 = u2 * u;
    return a * (2 * u3 - 3 * u2 + 1) + va * (u3 - 2 * u2 + u) + b * (3 * u2 - 2 * u3) + vb * (u3 - u2);
}

// Direction: the same kind of curve for rotations, a Bezier curve in cumulative form
// (Kim, Kim and Shin, "A general construction scheme for unit quaternion curves", 1995).
Quat Turn(const std::vector<Point> &p, size_t i, double u) {
    auto rotation = [&](size_t k) { return FromAngles(p[k].view.angles); };
    auto speed = [&](size_t k) {
        return Log(rotation(k).Inverse() * rotation(k + 1)) * (1 / (p[k + 1].tick - p[k].tick));
    };
    double h = p[i + 1].tick - p[i].tick, r = 1 - u;
    Vec first = SpeedAt(p, i, speed) * (h / 3), last = SpeedAt(p, i + 1, speed) * (h / 3);
    Vec middle = Log((rotation(i) * Exp(first)).Inverse() * (rotation(i + 1) * Exp(last * -1)));
    return rotation(i) * Exp(first * (1 - r * r * r)) * Exp(middle * (u * u * (3 - 2 * u))) * Exp(last * (u * u * u));
}

Quat TurnEvenly(const std::vector<Point> &p, size_t i, double u) {
    const Quat from = FromAngles(p[i].view.angles);
    return from * Exp(Log(from.Inverse() * FromAngles(p[i + 1].view.angles)) * u);
}

double Evenly(double from, double to, double u) { return from + (to - from) * u; }

} // namespace

View Evaluate(const Path &path, double tick) {
    const std::vector<Point> &points = path.points;
    if (tick <= points.front().tick) return points.front().view;
    if (tick >= points.back().tick) return points.back().view;
    size_t i = 0;
    while (tick >= points[i + 1].tick) i++;
    const double u = (tick - points[i].tick) / (points[i + 1].tick - points[i].tick);
    const View &from = points[i].view, &to = points[i + 1].view;
    if (u == 0) return from;
    View v;
    for (int axis = 0; axis < 3; axis++)
        v.position[axis] = path.straight[kPosition] ? Evenly(from.position[axis], to.position[axis], u)
                                                    : Curve(points, i, u, [](const View &w, int a) { return w.position[a]; }, axis);
    v.fov = path.straight[kFov] ? Evenly(from.fov, to.fov, u) : Curve(points, i, u, [](const View &w, int) { return w.fov; }, 0);
    v.fov = std::max(kMinFov, std::min(kMaxFov, v.fov)); // the curve can swing a little past its points
    ToAngles(path.straight[kAngles] ? TurnEvenly(points, i, u) : Turn(points, i, u), v.angles);
    return v;
}

bool Reaches(const Path &path, double tick) {
    return path.hold || (!path.points.empty() && tick >= path.points.front().tick && tick <= path.points.back().tick);
}

std::string Check(const View &v) {
    for (int a = 0; a < 3; a++) {
        if (!(std::fabs(v.position[a]) <= 65536)) return "position is outside the map";
        if (!(std::fabs(v.angles[a]) <= 360)) return "angles must be from -360 to 360";
    }
    return v.fov >= kMinFov && v.fov <= kMaxFov ? "" : "fov must be from 1 to 170";
}

std::string Check(const std::vector<Point> &points, size_t least) {
    if (points.size() < least) return "a path needs at least two points";
    for (size_t i = 0; i < points.size(); i++) {
        const std::string where = "point " + std::to_string(i + 1) + ": ";
        if (!(points[i].tick >= 0)) return where + "tick must not be negative";
        if (!(points[i].tick <= kMostTicks)) return where + "tick is too large";
        if (i && !(points[i].tick > points[i - 1].tick)) return where + "ticks must increase from point to point";
        if (const std::string problem = Check(points[i].view); !problem.empty()) return where + problem;
    }
    return "";
}

} // namespace campath
