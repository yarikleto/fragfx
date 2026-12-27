// Encodes without the game.
// Usage: encoder_test <output.mov> [frames] [crf] [speed]
//        encoder_test values <transparent|gray|exr> <output>   writes one frame of 64x48 with known values
//        encoder_test mux <video> <wav> <output.mov> <seconds> <slow>
#include "../src/core/encoder.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Each half of the picture, the lower one first, has 8 areas of 8 x 24 pixels with the values that encoder_test.sh expects.
static int Values(const std::string &what, const std::string &out) {
    const int w = 64, h = 48;
    std::vector<uint16_t> shades, straight;
    std::vector<float> distances;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int step = (y < h / 2 ? 0 : 8) + x / 8; // 0 to 15
            const uint16_t value = uint16_t(step * 4369);
            const uint16_t covers = uint16_t(step * 68); // of 1023
            shades.push_back(uint16_t(64 + step * 876 / 15));
            for (uint16_t v : {uint16_t(65535), value, uint16_t(65535 - value), uint16_t(covers << 6 | covers >> 4)}) straight.push_back(v);
            distances.push_back(float(step) * 1234.567f + 0.001f);
        }
    const bool exr = what == "exr", gray = what == "gray";
    const void *frame = exr ? (const void *)distances.data() : gray ? (const void *)shades.data() : straight.data();
    const size_t size = size_t(w * h) * (exr ? 4 : gray ? 2 : 8);
    encoder::VideoPipe pipe;
    std::string error;
    bool ok = pipe.Open(encoder::Ffmpeg(), out, out + ".log", w, h, 60, exr ? encoder::Preset::Exr : gray ? encoder::Preset::Gray : encoder::Preset::Transparent, {}, error);
    for (int f = 0; ok && f < 3; f++) ok = pipe.Write(frame, size, error);
    ok = pipe.Close(error) && ok;
    if (!ok) printf("error: %s\n", error.c_str());
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "values")) return Values(argv[2], argv[3]);
    if (argc == 7 && !strcmp(argv[1], "mux")) {
        std::string error, out = argv[4];
        bool ok = encoder::Mux(encoder::Ffmpeg(), argv[2], argv[3], out, out + ".log", atof(argv[5]), atoi(argv[6]),
                               encoder::Preset::ProRes, error);
        if (!ok) printf("error: %s\n", error.c_str());
        return ok ? 0 : 1;
    }
    const int w = 320, h = 180, frames = argc > 2 ? atoi(argv[2]) : 120;
    std::string error, out = argv[1], ffmpeg = encoder::Ffmpeg();
    encoder::Quality quality;
    if (argc > 3) quality.crf = atoi(argv[3]);
    if (argc > 4) quality.speed = argv[4];
    encoder::VideoPipe pipe;
    std::vector<unsigned char> px(w * h * 4);
    bool ok = !ffmpeg.empty() && pipe.Open(ffmpeg, out, out + ".log", w, h, 60, encoder::Preset::H264, quality, error);
    for (int f = 0; ok && f < frames; f++) {
        for (int i = 0; i < w * h; i++) { // top half red, bottom half blue, in bottom-up BGRA
            bool top = i >= w * h / 2;
            px[i * 4] = top ? 0 : 255, px[i * 4 + 1] = i % w > w / 2 ? rand() % 256 : 0, px[i * 4 + 2] = top ? 255 : 0, px[i * 4 + 3] = 255;
        }
        ok = pipe.Write(px.data(), px.size(), error);
    }
    ok = pipe.Close(error) && ok;
    if (!ok) printf("error: %s\n", error.empty() ? "ffmpeg not found" : error.c_str());
    return ok ? 0 : 1;
}
