#include "cutout.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <thread>

namespace cutout {
namespace {

constexpr int kColors = 3, kSteps = 1023, kSmallestDifference = 2;

// Without negative numbers this is much faster than std::lround.
int Round(float value) { return int(value + 0.5f); }

template <typename F> void ForEach(size_t count, F work) {
    const size_t threads = std::clamp<size_t>(std::thread::hardware_concurrency(), 1, 8), least = 20000;
    const size_t share = std::max(least, count / threads + 1);
    std::vector<std::thread> others;
    auto part = [&work](size_t from, size_t to) {
        for (size_t i = from; i < to; i++) work(i);
    };
    for (size_t from = share; from < count; from += share) others.emplace_back(part, from, std::min(count, from + share));
    part(0, std::min(count, share));
    for (std::thread &thread : others) thread.join();
}

uint16_t From8Bit(float value) { return uint16_t(Round(std::clamp(value, 0.0f, 255.0f) * 257)); }
// ProRes keeps 10 bits, so everything is worked out for a transparency that it can keep.
int ToStep(float share) { return int(Round(std::clamp(share, 0.0f, 1.0f) * kSteps)); }
uint16_t FromStep(int step) { return uint16_t(step << 6 | step >> 4); }
float ToShare(uint16_t value) { return float(value >> 6) / kSteps; }

float Covers(const Both &both, size_t at) {
    int light = 0;
    for (int c = 0; c < kColors; c++) light += both.white[at + size_t(c)] - both.black[at + size_t(c)];
    return 1 - std::clamp(float(light) / (255 * kColors), 0.0f, 1.0f);
}

// The least that something must cover to turn one color into the other.
float Needed(const uint8_t *clean, const uint8_t *world) {
    int difference = 0;
    float needed = 0;
    for (int c = 0; c < kColors; c++) {
        const int from = world[c], to = clean[c];
        difference = std::max(difference, std::abs(to - from));
        if (to > from) needed = std::max(needed, float(to - from) / float(255 - from));
        if (to < from) needed = std::max(needed, float(from - to) / float(from));
    }
    return difference > kSmallestDifference ? needed : 0;
}

} // namespace

Shades Coverage(const Figures &figures, bool weapon) {
    Shades coverage(figures.players.black.size() / 4);
    ForEach(coverage.size(), [&](size_t i) {
        const float inFront = weapon ? Covers(figures.weapon, i * 4) : 0;
        const float player = Covers(figures.players, i * 4) * (1 - Covers(figures.effects, i * 4));
        coverage[i] = FromStep(ToStep(inFront + (1 - inFront) * player));
    });
    return coverage;
}

Straight CutPlayers(const Shades &coverage, const Bgra &clean, const Bgra &world) {
    Straight cut(coverage.size() * 4);
    ForEach(coverage.size(), [&](size_t i) {
        const uint8_t *with = &clean[i * 4], *without = &world[i * 4];
        const int step = std::max(int(coverage[i] >> 6), int(std::ceil(Needed(with, without) * kSteps - 0.001f)));
        if (!step) return;
        const float share = float(step) / kSteps;
        for (int c = 0; c < kColors; c++)
            cut[i * 4 + size_t(2 - c)] = From8Bit((float(with[c]) - (1 - share) * float(without[c])) / share);
        cut[i * 4 + 3] = FromStep(step);
    });
    return cut;
}

Straight CutHud(const Both &hud) {
    Straight cut(hud.black.size());
    ForEach(cut.size() / 4, [&](size_t i) {
        const size_t at = i * 4;
        const int step = ToStep(Covers(hud, at));
        if (!step) return;
        for (int c = 0; c < kColors; c++) cut[at + size_t(2 - c)] = From8Bit(float(hud.black[at + size_t(c)]) * kSteps / float(step));
        cut[at + 3] = FromStep(step);
    });
    return cut;
}

void Premultiply(Straight &picture) {
    ForEach(picture.size() / 4, [&](size_t i) {
        for (size_t c = i * 4; c < i * 4 + kColors; c++) picture[c] = uint16_t(Round(float(picture[c]) * ToShare(picture[i * 4 + 3])));
    });
}

Bgra PutOver(const Straight &picture, layers::Background background) {
    const bool white = background == layers::Background::White;
    const float behind[kColors] = {white ? 255.0f : 0, white || background == layers::Background::Green ? 255.0f : 0, white ? 255.0f : 0};
    Bgra over(picture.size());
    ForEach(over.size() / 4, [&](size_t i) {
        const size_t at = i * 4;
        const float share = ToShare(picture[at + 3]);
        for (size_t c = 0; c < kColors; c++)
            over[at + c] = uint8_t(Round(share * float(picture[at + 2 - c]) / 257 + (1 - share) * behind[c]));
        over[at + 3] = 255;
    });
    return over;
}

Distances ToDistances(std::vector<float> depth, double nearest, double farthest) {
    const float product = float(nearest * farthest), range = float(farthest - nearest), last = float(farthest);
    ForEach(depth.size(), [&](size_t i) { depth[i] = std::min(last, product / (last - depth[i] * range)); });
    return depth;
}

void KeepPlayers(Distances &distances, const Figures &figures, bool weapon, double farthest) {
    const Shades coverage = Coverage(figures, weapon);
    ForEach(distances.size(), [&](size_t i) {
        // At a smoothed edge the distance is that of the wall behind, unless most of the pixel is a player.
        const bool solid = Covers(figures.players, i * 4) >= 0.5f || (weapon && Covers(figures.weapon, i * 4) >= 0.5f);
        if (!coverage[i] || !solid) distances[i] = float(farthest);
    });
}

Shades ToShades(const Distances &distances, const layers::Layer &layer) {
    const float near = float(layer.near), far = float(layer.far);
    Shades shades(distances.size());
    ForEach(shades.size(), [&](size_t i) {
        const float at = std::clamp(distances[i], near, far);
        float share = 0;
        switch (layer.curve) {
        case layers::Curve::Linear: share = (at - near) / (far - near); break;
        case layers::Curve::Log: share = std::log(at / near) / std::log(far / near); break;
        case layers::Curve::Inverse: share = (1 / near - 1 / at) / (1 / near - 1 / far); break;
        }
        shades[i] = uint16_t(Round(std::clamp(share, 0.0f, 1.0f) * 65535));
    });
    return shades;
}

void ToVideoLevels(Shades &shades) {
    ForEach(shades.size(), [&](size_t i) { shades[i] = uint16_t(64 + Round(float(shades[i]) * (940 - 64) / 65535)); });
}

} // namespace cutout
