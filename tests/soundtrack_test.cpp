// Simulates the WAV growth measured in the game and checks where each frame's sound ends up.
#include "../src/core/soundtrack.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

// Every stereo sample stores the frame that produced it, so misplaced sound is easy to spot.
static bool Case(const char *name, int fps, int frames, long lead, int pauseFrom, int pauseTo) {
    const double per = 44100.0 / fps;
    std::string in = "build/st_in.wav", out = "build/st_out.wav", error;
    unlink(out.c_str());
    std::vector<uint32_t> pcm(lead, 0xffffffff);
    std::vector<long> at;
    double produced = lead;
    for (int k = 0; k < frames; k++) {
        if (k < pauseFrom || k >= pauseTo) {
            produced += per;
            while (pcm.size() < size_t(produced)) pcm.push_back(k);
        }
        at.push_back(long(produced) / 512 * 512); // whole blocks only
    }
    FILE *f = fopen(in.c_str(), "wb");
    char header[44] = {};
    fwrite(header, 1, 44, f), fwrite(pcm.data(), 4, pcm.size(), f), fclose(f);

    if (!soundtrack::Align(in, at, fps, out, error)) return printf("FAIL %s: %s\n", name, error.c_str()), false;
    std::vector<uint32_t> got(soundtrack::SampleCount(out));
    f = fopen(out.c_str(), "rb"), fseek(f, 44, SEEK_SET);
    size_t n = fread(got.data(), 4, got.size(), f);
    fclose(f);
    const double limit = per / 44.1 / 2 + 12; // half a frame plus one block, in ms
    int misplaced = 0;
    for (size_t s = 0; s < n; s++) {
        int64_t frame = got[s];
        if (!frame) continue; // silence
        if (std::fabs(s / per - (frame == 0xffffffff ? -1 : frame) - 0.5) * per / 44.1 > limit) misplaced++;
    }
    bool ok = n == size_t(frames * per + 0.5) && misplaced < 88; // at most 2 ms, only at a pause
    printf("%s %s (%d misplaced samples)\n", ok ? "PASS" : "FAIL", name, misplaced);
    return ok;
}

int main() {
    bool ok = Case("steady 60 fps with lead", 60, 600, 3300, 0, 0);
    ok &= Case("30 fps", 30, 300, 9400, 0, 0);
    ok &= Case("300 fps", 300, 1500, 1800, 0, 0);
    ok &= Case("pause in the middle", 60, 600, 3300, 200, 320);
    ok &= Case("paused at the start", 60, 400, 0, 0, 120);
    ok &= Case("paused at the end", 60, 400, 1000, 300, 400);
    return ok ? 0 : 1;
}
