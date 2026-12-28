#pragma once
#include "formats.h"
#include <string>
#include <vector>

namespace ffmpeg {

using Arguments = std::vector<std::string>;
struct Shape {
    int width, height, fps;
};
inline const std::string kSilence = "silence";

Arguments ForVideo(const std::string &ffmpeg, const std::string &out, const Shape &shape, const formats::Format &format, formats::Source source);
Arguments ForCompleting(const std::string &ffmpeg, const std::string &video, const std::string &wav, const std::string &out, double seconds, int slow,
                        const formats::Format &format);
Arguments ForSound(const std::string &ffmpeg, const std::string &wav, const std::string &out, double seconds, int slow);
size_t BytesPerPixel(formats::Source source);

}
