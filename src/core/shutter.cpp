#include "shutter.h"
#include <algorithm>

namespace shutter {
namespace {

double OpenSeconds(const Blur &blur, int picturesPerSecond) { return blur.degrees / 360 / picturesPerSecond; }

}

bool Check(const Blur &blur, std::string &error) {
    if (blur.samples < kFewestSamples || blur.samples > kMostSamples) return error = "samples must be a whole number from 2 to 64", false;
    if (!(blur.degrees >= 1 && blur.degrees <= 360)) return error = "shutter must be from 1 to 360 degrees", false;
    if (!(blur.trail >= 0 && blur.trail <= kMostTrail)) return error = "trail must be from 0 to 90 percent", false;
    return true;
}

bool Fits(const Blur &blur, int picturesPerSecond, std::string &error) {
    if (blur.IsOff()) return true;
    const int most = std::min(kMostSamples, int(OpenSeconds(blur, picturesPerSecond) / kShortestStep));
    if (blur.samples <= most) return true;
    error = "the game cannot make steps that short. ";
    error += most < kFewestSamples ? "Open the shutter wider, or use less slow motion or fps" : "With this shutter, fps and slow motion, up to " + std::to_string(most) + " samples are possible";
    return false;
}

double StepAfter(const Blur &blur, int picturesPerSecond, int sample) {
    const double whole = 1.0 / picturesPerSecond;
    if (blur.IsOff()) return whole;
    const double open = OpenSeconds(blur, picturesPerSecond) / blur.samples;
    return sample + 1 < blur.samples ? open : whole - open * (blur.samples - 1);
}

double MiddleOf(const Blur &blur, int picturesPerSecond) { return blur.IsOff() ? 0 : StepAfter(blur, picturesPerSecond, 0) * (blur.samples / 2); }

Part FirstPart(const Blur &blur) { return {0, blur.samples, float(blur.trail / 100), true}; }

}
