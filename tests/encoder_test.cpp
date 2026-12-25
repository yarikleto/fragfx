// Encodes generated frames without the game. Usage: encoder_test <output.mov> [frames]
#include "../src/core/encoder.h"
#include <cstdio>
#include <cstdlib>

int main(int argc, char **argv) {
    const int w = 320, h = 180, frames = argc > 2 ? atoi(argv[2]) : 120;
    std::string error, out = argv[1], ffmpeg = encoder::FindFfmpeg();
    encoder::VideoPipe pipe;
    std::vector<unsigned char> px(w * h * 4);
    bool ok = !ffmpeg.empty() && pipe.Open(ffmpeg, out, out + ".log", w, h, 60, encoder::Preset::H264, error);
    for (int f = 0; ok && f < frames; f++) {
        for (int i = 0; i < w * h; i++) { // top half red, bottom half blue, in bottom-up BGRA
            bool top = i >= w * h / 2;
            px[i * 4] = top ? 0 : 255, px[i * 4 + 1] = 0, px[i * 4 + 2] = top ? 255 : 0, px[i * 4 + 3] = 255;
        }
        ok = pipe.Write(px.data(), px.size(), error);
    }
    ok = pipe.Close(error) && ok;
    if (!ok) printf("error: %s\n", error.empty() ? "ffmpeg not found" : error.c_str());
    return ok ? 0 : 1;
}
