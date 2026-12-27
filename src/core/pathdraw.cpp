#include "pathdraw.h"
#include "rotation.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace pathdraw {
namespace {

using campath::Path;
using campath::View;
using rotation::Vec;

constexpr Color kPathColor{0.35f, 0.8f, 1}, kPointColor{1, 1, 1}, kSelectedColor{1, 0.6f, 0.1f};
constexpr Color kAxisColors[] = {{1, 0.25f, 0.25f}, {0.3f, 1, 0.3f}, {0.35f, 0.5f, 1}};
constexpr double kNear = 1, kPointSize = 4, kAxisLength = 24, kCameraLength = 28;
constexpr int kPiecesPerPart = 24;

struct Axes {
    Vec ahead, left, up;
};
Axes AxesOf(const View &v) {
    const rotation::Quat q = rotation::FromAngles(v.angles);
    return {Rotate(q, Vec{1, 0, 0}), Rotate(q, Vec{0, 1, 0}), Rotate(q, Vec{0, 0, 1})};
}
Vec Place(const View &v) { return {v.position[0], v.position[1], v.position[2]}; }
double Dot(const Vec &a, const Vec &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Spot At(const Vec &v) { return {{v.x, v.y, v.z}}; }
Vec From(const Spot &s) { return {s.at[0], s.at[1], s.at[2]}; }

// The strokes of a digit in a field that is 1 wide and 2 high.
const std::vector<std::pair<int, int>> &Strokes(int digit) { // corners: 0 1 bottom, 2 3 middle, 4 5 top
    static const std::pair<int, int> all[7] = {{4, 5}, {3, 5}, {1, 3}, {0, 1}, {0, 2}, {2, 4}, {2, 3}};
    static const int shown[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    static const auto digits = [] {
        std::vector<std::vector<std::pair<int, int>>> made(10);
        for (int d = 0; d < 10; d++)
            for (int s = 0; s < 7; s++)
                if (shown[d] >> s & 1) made[size_t(d)].push_back(all[s]);
        return made;
    }();
    return digits[size_t(digit)];
}

} // namespace

Scene Build(const Path &path, const Choice &choice) {
    Scene scene;
    const auto &points = path.points;
    for (size_t i = 0; i + 1 < points.size(); i++) {
        Vec last = Place(points[i].view);
        for (int piece = 1; piece <= kPiecesPerPart; piece++) {
            const double tick = points[i].tick + (points[i + 1].tick - points[i].tick) * piece / kPiecesPerPart;
            const Vec next = Place(piece == kPiecesPerPart ? points[i + 1].view : campath::Evaluate(path, tick));
            scene.strokes.push_back({At(last), At(next), kPathColor});
            last = next;
        }
    }
    for (size_t i = 0; i < points.size(); i++) {
        const View &v = points[i].view;
        const Vec at = Place(v);
        const Color color = points[i].selected ? kSelectedColor : kPointColor;
        const Vec world[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (const Vec &axis : world) scene.strokes.push_back({At(at + axis * -kPointSize), At(at + axis * kPointSize), color});
        if (choice.axes) {
            const Axes axes = AxesOf(v);
            const Vec own[] = {axes.ahead, axes.left, axes.up};
            for (int a = 0; a < 3; a++) scene.strokes.push_back({At(at), At(at + own[a] * kAxisLength), kAxisColors[a]});
        }
        if (choice.cameras) {
            const Axes axes = AxesOf(v);
            const double wide = kCameraLength * std::min(2.0, std::tan(v.fov * M_PI / 360)), high = wide * 9 / 16;
            Vec corners[4];
            for (int c = 0; c < 4; c++)
                corners[c] = at + axes.ahead * kCameraLength + axes.left * (c == 0 || c == 3 ? wide : -wide) + axes.up * (c < 2 ? high : -high);
            for (int c = 0; c < 4; c++) {
                scene.strokes.push_back({At(at), At(corners[c]), color});
                scene.strokes.push_back({At(corners[c]), At(corners[(c + 1) % 4]), color});
            }
        }
        if (choice.numbers > 0) scene.labels.push_back({At(at), int(i) + 1, color});
    }
    return scene;
}

std::vector<Line> Project(const Scene &scene, const View &view, double aspect, double numbers) {
    const Axes axes = AxesOf(view);
    const Vec eye = Place(view);
    // The game's field of view is meant for a picture of 4:3 and gets wider with it.
    const double wide = std::tan(view.fov * M_PI / 360) * aspect * 3 / 4, high = wide / aspect;
    auto seen = [&](const Spot &spot) { // to the right, up, ahead
        const Vec d = From(spot) + eye * -1;
        return Vec{-Dot(d, axes.left), Dot(d, axes.up), Dot(d, axes.ahead)};
    };
    auto flat = [&](const Vec &v, double *out) { out[0] = v.x / v.z / wide, out[1] = v.y / v.z / high; };

    std::vector<Line> lines;
    lines.reserve(scene.strokes.size());
    for (const Stroke &stroke : scene.strokes) {
        Vec a = seen(stroke.from), b = seen(stroke.to);
        if (a.z < kNear && b.z < kNear) continue;
        if (a.z < kNear) a = a + (b + a * -1) * ((kNear - a.z) / (b.z - a.z));
        if (b.z < kNear) b = b + (a + b * -1) * ((kNear - b.z) / (a.z - b.z));
        Line line{{0, 0}, {0, 0}, stroke.color};
        flat(a, line.from), flat(b, line.to);
        if (std::max(line.from[0], line.to[0]) < -1 || std::min(line.from[0], line.to[0]) > 1 || std::max(line.from[1], line.to[1]) < -1 ||
            std::min(line.from[1], line.to[1]) > 1)
            continue;
        lines.push_back(line);
    }
    const double digitHigh = numbers / 540, digitWide = digitHigh / 2 / aspect;
    for (const Label &label : scene.labels) {
        const Vec v = seen(label.at);
        double at[2];
        if (v.z < kNear) continue;
        flat(v, at);
        if (std::fabs(at[0]) > 1 || std::fabs(at[1]) > 1) continue;
        at[0] += digitWide / 2, at[1] += digitHigh / 2;
        for (char c : std::to_string(label.number)) {
            for (const auto &[from, to] : Strokes(c - '0'))
                lines.push_back({{at[0] + from % 2 * digitWide, at[1] + from / 2 * digitHigh / 2},
                                 {at[0] + to % 2 * digitWide, at[1] + to / 2 * digitHigh / 2},
                                 label.color});
            at[0] += digitWide * 1.5;
        }
    }
    return lines;
}

} // namespace pathdraw
