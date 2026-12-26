// Runs ffmpeg as a child process and feeds it raw frames. No game or platform dependencies.
#pragma once
#include <cstddef>
#include <string>
#include <sys/types.h>
#include <vector>

namespace encoder {

enum class Preset { H264, ProRes };

// For H.264 only: 1 is the best picture, 51 the smallest file. Slower speeds make smaller files.
struct Quality {
    int crf = 16;
    std::string speed = "fast";
};

// $AFX_FFMPEG, which `fragfx` sets when it starts the game. Empty if that is not a program.
std::string Ffmpeg();

class VideoPipe {
public:
    // Frames are BGRA, bottom row first (OpenGL order). Messages from ffmpeg go to logPath.
    bool Open(const std::string &ffmpeg, const std::string &out, const std::string &logPath, int width, int height,
              int fps, Preset preset, const Quality &quality, std::string &error);
    bool Write(const void *data, size_t size, std::string &error); // blocks while ffmpeg is busy
    bool Close(std::string &error);                                // waits until the file is complete
    bool IsOpen() const { return fd_ >= 0; }

private:
    int fd_ = -1;
    pid_t pid_ = -1;
    std::string log_;
};

// Adds the WAV to the video without re-encoding the picture. The sound is made `slow` times longer.
bool Mux(const std::string &ffmpeg, const std::string &video, const std::string &wav, const std::string &out,
         const std::string &logPath, double seconds, int slow, Preset preset, std::string &error);

} // namespace encoder
