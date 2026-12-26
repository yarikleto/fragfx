// Encodes without the game.
// Usage: encoder_test <output.mov> [frames] [crf] [speed]
//        encoder_test mux <video> <wav> <output.mov> <seconds> <slow>
#include "../src/core/encoder.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main(int argc, char **argv) {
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
