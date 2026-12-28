#pragma once
#include <cstddef>
#include <memory>
#include <string>
#include <sys/types.h>
#include <vector>

namespace encoder {

struct Picture {
    std::shared_ptr<const void> data;
    size_t size;
};

enum class Preset {
    H264,
    ProRes,
    Transparent,
    Gray,
    Exr,
};

struct Quality {
    int crf = 16;
    std::string speed = "fast";
};

std::string Ffmpeg();

class VideoPipe {
public:
    bool Open(const std::string &ffmpeg, const std::string &out, const std::string &logPath, int width, int height,
              int fps, Preset preset, const Quality &quality, std::string &error);
    bool Write(const void *data, size_t size, std::string &error);
    bool Close(std::string &error);
    bool IsOpen() const { return fd_ >= 0; }

private:
    int fd_ = -1;
    pid_t pid_ = -1;
    std::string log_;
};

bool Mux(const std::string &ffmpeg, const std::string &video, const std::string &wav, const std::string &out,
         const std::string &logPath, double seconds, int slow, Preset preset, std::string &error);

}
