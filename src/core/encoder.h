#pragma once
#include "ffmpeg.h"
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

using ffmpeg::Shape;

std::string Ffmpeg();

class VideoPipe {
public:
    bool Open(const std::string &ffmpeg, const std::string &out, const std::string &logPath, const Shape &shape,
              const formats::Format &format, formats::Source source, std::string &error);
    bool Write(const void *data, size_t size, std::string &error);
    bool Close(std::string &error);
    bool IsOpen() const { return fd_ >= 0; }

private:
    int fd_ = -1;
    pid_t pid_ = -1;
    std::string log_;
};

bool Mux(const std::string &ffmpeg, const std::string &video, const std::string &wav, const std::string &out,
         const std::string &logPath, double seconds, int slow, const formats::Format &format, std::string &error);

bool SaveSound(const std::string &ffmpeg, const std::string &wav, const std::string &out, const std::string &logPath, double seconds, int slow, std::string &error);

bool Try(const std::string &ffmpeg, const std::string &out, const std::string &muxed, const std::string &logPath, const Shape &shape,
         const formats::Format &format, formats::Source source, std::string &error);

std::string PictureName(const formats::Format &format, unsigned long long number);
void RemovePictures(const std::string &folder, const formats::Format &format, unsigned long long first);

}
