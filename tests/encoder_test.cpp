#include "../src/core/encoder.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

using formats::Source;

static formats::Format FormatFor(const std::string &what) {
    const size_t colon = what.find(':');
    formats::List own;
    std::string error;
    for (const char *line : {"bmp bmp -c:v bmp", "tga tga -c:v targa", "x264 mkv -c:v libx264 -crf 1", "qtrle mov -c:v qtrle"}) formats::Read(own, line, error);
    return what == "exr" ? formats::Distances() : *formats::Find(own, colon == std::string::npos ? "prores4444" : what.substr(colon + 1));
}

static int Colors(const std::string &name, const std::string &out) {
    constexpr int w = 63, h = 47;
    std::vector<unsigned char> px(w * h * 4);
    for (size_t i = 0; i < px.size(); i++) px[i] = (unsigned char)(rand());
    encoder::VideoPipe pipe;
    std::string error;
    bool ok = pipe.Open(encoder::Ffmpeg(), out, out + ".log", {w, h, 60}, *formats::Find({}, name), Source::Colors, error) && pipe.Write(px.data(), px.size(), error);
    ok = pipe.Close(error) && ok;
    FILE *file = fopen((out + ".raw").c_str(), "wb");
    for (int y = h - 1; y >= 0; y--)
        for (int x = 0; x < w; x++) fwrite(&px[size_t(y * w + x) * 4], 1, 3, file);
    fclose(file);
    if (!ok) printf("error: %s\n", error.c_str());
    return ok ? 0 : 1;
}

static int Values(const std::string &what, const std::string &out) {
    const int w = 64, h = 48;
    const bool exr = what == "exr", gray = !what.find("gray"), full = gray && formats::PixelsOf(FormatFor(what), Source::Gray).isRgb;
    std::vector<uint16_t> shades, straight;
    std::vector<float> distances;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int step = (y < h / 2 ? 0 : 8) + x / 8;
            const uint16_t value = uint16_t(step * 4369);
            const uint16_t covers = uint16_t(step * 68);
            shades.push_back(uint16_t(full ? step * 4369 : 64 + step * 876 / 15));
            for (uint16_t v : {uint16_t(65535), value, uint16_t(65535 - value), uint16_t(covers << 6 | covers >> 4)}) straight.push_back(v);
            distances.push_back(float(step) * 1234.567f + 0.001f);
        }
    const void *frame = exr ? (const void *)distances.data() : gray ? (const void *)shades.data() : straight.data();
    const size_t size = size_t(w * h) * (exr ? 4 : gray ? 2 : 8);
    encoder::VideoPipe pipe;
    std::string error;
    bool ok = pipe.Open(encoder::Ffmpeg(), out, out + ".log", {w, h, 60}, FormatFor(what), exr ? Source::Distances : full ? Source::FullGray : gray ? Source::Gray : Source::Clear, error);
    for (int f = 0; ok && f < 3; f++) ok = pipe.Write(frame, size, error);
    ok = pipe.Close(error) && ok;
    if (!ok) printf("error: %s\n", error.c_str());
    return ok ? 0 : 1;
}

static int Commands() {
    const auto print = [](const ffmpeg::Arguments &args) {
        for (const std::string &arg : args) printf("%s%s", &arg == &args[0] ? "" : " ", arg.c_str());
        printf("\n");
    };
    formats::Format smaller = *formats::Find({}, "h264");
    formats::Set(smaller.options, "-preset", "slow"), formats::Set(smaller.options, "-crf", "23");
    const formats::Format &h264 = *formats::Find({}, "h264"), &prores = *formats::Find({}, "prores"), &clear = *formats::Find({}, "prores4444");
    for (const auto &[format, source] : {std::pair{h264, Source::Colors}, {smaller, Source::Colors}, {prores, Source::Colors}, {clear, Source::Clear}, {clear, Source::Gray}, {formats::Distances(), Source::Distances}})
        print(ffmpeg::ForVideo("ffmpeg", "/a/50% b", {641, 480, 60}, format, source));
    for (const auto &format : {h264, prores})
        for (const int slow : {1, 5})
            for (const char *wav : {"", "/a/b.wav"}) print(ffmpeg::ForCompleting("ffmpeg", "/a/b.part", wav, "/a/b", 1.5, slow, format));
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "commands")) return Commands();
    if (argc == 4 && !strcmp(argv[1], "values")) return Values(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "colors")) return Colors(argv[2], argv[3]);
    if (argc == 7 && !strcmp(argv[1], "mux")) {
        std::string error, out = argv[4];
        bool ok = encoder::Mux(encoder::Ffmpeg(), argv[2], argv[3], out, out + ".log", atof(argv[5]), atoi(argv[6]),
                               *formats::Find({}, "prores"), error);
        if (!ok) printf("error: %s\n", error.c_str());
        return ok ? 0 : 1;
    }
    const int w = 320, h = 180, frames = argc > 2 ? atoi(argv[2]) : 120;
    std::string error, out = argv[1], ffmpeg = encoder::Ffmpeg();
    formats::Format format = *formats::Find({}, "h264");
    if (argc > 3) formats::Set(format.options, "-crf", argv[3]);
    if (argc > 4) formats::Set(format.options, "-preset", argv[4]);
    encoder::VideoPipe pipe;
    std::vector<unsigned char> px(w * h * 4);
    bool ok = !ffmpeg.empty() && pipe.Open(ffmpeg, out, out + ".log", {w, h, 60}, format, Source::Colors, error);
    for (int f = 0; ok && f < frames; f++) {
        for (int i = 0; i < w * h; i++) {
            bool top = i >= w * h / 2;
            px[i * 4] = top ? 0 : 255, px[i * 4 + 1] = i % w > w / 2 ? rand() % 256 : 0, px[i * 4 + 2] = top ? 255 : 0, px[i * 4 + 3] = 255;
        }
        ok = pipe.Write(px.data(), px.size(), error);
    }
    ok = pipe.Close(error) && ok;
    if (!ok) printf("error: %s\n", error.empty() ? "ffmpeg not found" : error.c_str());
    return ok ? 0 : 1;
}
