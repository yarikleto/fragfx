#include "../src/core/shutter.h"
#include <cmath>
#include <cstdio>

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}

int main() {
    using namespace shutter;
    std::string error;
    int tried = 0;
    bool exact = true, longEnough = true, inside = true;
    for (int fps : {24, 25, 30, 50, 60, 120, 240, 300})
        for (int slow = 1; slow <= 10; slow++)
            for (int samples = kFewestSamples; samples <= kMostSamples; samples++)
                for (double degrees : {1.0, 45.0, 90.0, 180.0, 270.0, 360.0}) {
                    const Blur blur{samples, degrees, 0};
                    if (fps * slow > 2000 || !Fits(blur, fps * slow, error)) continue;
                    double sum = 0, whole = 1.0 / (fps * slow);
                    for (int sample = 0; sample < samples; sample++) {
                        const double step = StepAfter(blur, fps * slow, sample);
                        longEnough = longEnough && step >= kShortestStep;
                        sum += step;
                    }
                    exact = exact && std::fabs(sum - whole) < 1e-15;
                    inside = inside && MiddleOf(blur, fps * slow) < whole * degrees / 360;
                    tried++;
                }
    Expect("many settings fit", tried > 5000);
    Expect("the steps of a picture add up to its time", exact);
    Expect("no step is too short", longEnough);
    Expect("the middle is while the shutter is open", inside);
    Expect("without blur a step is a picture", StepAfter({}, 60, 0) == 1.0 / 60 && MiddleOf({}, 60) == 0);
    Expect("180 degrees with 8 samples at 60", std::fabs(StepAfter({8, 180, 0}, 60, 0) - 1.0 / 960) < 1e-15 && std::fabs(StepAfter({8, 180, 0}, 60, 7) - 9.0 / 960) < 1e-15);
    Expect("too many samples name the most", !Fits({32, 180, 0}, 300, error) && error.find("up to 13 samples") != std::string::npos && Fits({13, 180, 0}, 300, error));
    Expect("no samples fit", !Fits({2, 5, 0}, 600, error) && error.find("wider") != std::string::npos);
    Expect("limits", Check({2, 1, 0}, error) && Check({64, 360, 90}, error) && !Check({1, 180, 0}, error) && !Check({65, 180, 0}, error) && !Check({8, 0, 0}, error) &&
                         !Check({8, 361, 0}, error) && !Check({8, 180, 91}, error) && !Check({8, NAN, 0}, error));
    Part part = FirstPart({4, 180, 50});
    float shares = 0;
    for (; !part.IsLast(); part = part.Next()) shares += part.Share();
    Expect("the first picture has no trail", std::fabs(shares + part.Share() - 1) < 1e-6);
    part = part.Next();
    Expect("later pictures leave room for it", part.sample == 0 && !part.isFirstPicture && std::fabs(part.Share() - 0.125) < 1e-6);
    return g_failed != 0;
}
