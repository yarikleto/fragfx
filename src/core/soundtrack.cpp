#include "soundtrack.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

namespace soundtrack {
namespace {
constexpr double kPauseSamples = 2048;

void Put32(unsigned char *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = v >> (8 * i);
}
}

long SampleCount(const std::string &wav) {
    struct stat st;
    if (stat(wav.c_str(), &st)) return -1;
    return std::max(0L, long(st.st_size - kHeaderSize) / kBytesPerSample);
}

bool Align(const std::string &wav, const std::vector<long> &at, int fps, const std::string &out, std::string &error) {
    const double perFrame = double(kSampleRate) / fps;
    const long frames = long(at.size()), total = SampleCount(wav), length = long(frames * perFrame + 0.5);
    std::vector<uint32_t> in(std::max(0L, total)), result(length, 0);

    FILE *f = fopen(wav.c_str(), "rb");
    bool ok = f && !fseek(f, kHeaderSize, SEEK_SET) && fread(in.data(), kBytesPerSample, in.size(), f) == in.size();
    if (f) fclose(f);
    if (!ok) {
        error = "cannot read the game's sound file";
        return false;
    }

    long copied = 0;
    double previous = 0;
    for (long first = 0; first < frames;) {
        long last = first, lastGrowth = first;
        for (long k = first + 1; k < frames; k++) {
            if (at[k] != at[k - 1]) lastGrowth = k;
            else if ((k - lastGrowth) * perFrame > kPauseSamples) break;
            last = k;
        }
        bool paused = last + 1 < frames;
        if (paused) last = lastGrowth;
        double offset = -1e18;
        for (long k = std::min(first + 5, last); k <= last; k++) offset = std::max(offset, at[k] - (k + 1) * perFrame);
        long end = paused ? at[last] : total;
        for (long s = copied; s < end && s < total; s++) {
            long to = s - long(offset);
            if (first && to < long(first * perFrame)) to = s - long(previous);
            if (to >= 0 && to < length) result[to] = in[s];
        }
        copied = end;
        previous = offset;
        first = last + 1;
        while (paused && first < frames && at[first] == at[last]) first++;
    }

    unsigned char h[kHeaderSize];
    const uint32_t bytes = uint32_t(length) * kBytesPerSample;
    memcpy(h, "RIFF\0\0\0\0WAVEfmt \20\0\0\0\1\0\2\0", 24);
    Put32(h + 4, bytes + 36);
    Put32(h + 24, kSampleRate);
    Put32(h + 28, kSampleRate * kBytesPerSample);
    memcpy(h + 32, "\4\0\20\0data", 8);
    Put32(h + 40, bytes);
    f = fopen(out.c_str(), "wbx");
    ok = f && fwrite(h, 1, sizeof h, f) == sizeof h &&
         fwrite(result.data(), kBytesPerSample, result.size(), f) == result.size();
    if (f && fclose(f)) ok = false;
    if (!ok) error = "cannot write " + out;
    return ok;
}

}
