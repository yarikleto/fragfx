#pragma once
#include <string>

namespace shutter {

constexpr int kFewestSamples = 2, kMostSamples = 64;
constexpr double kShortestStep = 0.00012, kMostTrail = 90;

struct Blur {
    int samples = 1;
    double degrees = 180, trail = 0;
    bool IsOff() const { return samples < kFewestSamples; }
    bool operator==(const Blur &other) const { return samples == other.samples && degrees == other.degrees && trail == other.trail; }
};

bool Check(const Blur &blur, std::string &error);
bool Fits(const Blur &blur, int picturesPerSecond, std::string &error);
double StepAfter(const Blur &blur, int picturesPerSecond, int sample);
double MiddleOf(const Blur &blur, int picturesPerSecond);

struct Part {
    int sample = 0, samples = 1;
    float trail = 0;
    bool isFirstPicture = true;
    bool IsWhole() const { return samples < kFewestSamples; }
    bool IsMiddle() const { return sample == samples / 2; }
    bool IsLast() const { return sample + 1 >= samples; }
    float Share() const { return (isFirstPicture ? 1 : 1 - trail) / float(samples); }
    Part Next() const { return IsLast() ? Part{0, samples, trail, false} : Part{sample + 1, samples, trail, isFirstPicture}; }
};
Part FirstPart(const Blur &blur);

}
