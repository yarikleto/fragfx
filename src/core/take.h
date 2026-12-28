#pragma once
#include "encoder.h"
#include "layers.h"
#include <string>
#include <thread>
#include <vector>

namespace take {

struct Settings {
    std::string ffmpeg;
    int fps = 60, slow = 1;
    encoder::Preset preset = encoder::Preset::H264;
    encoder::Quality quality;
    bool allOrNothing = false;
    unsigned long long spare = 500 << 20;
};

struct File {
    std::string layer, path;
};

struct Outcome {
    std::string error;
    std::vector<File> saved;
};

void Remove(const std::vector<File> &files);

class Take {
public:
    bool Prepare(const std::string &video, const layers::List &layers, const Settings &settings, std::string &error);
    void Announce(const std::vector<std::string> &others);
    bool Open(int width, int height, std::string &error);
    bool IsOpen() const { return open_; }
    bool WriteFrame(const std::vector<encoder::Picture> &pictures, std::string &error);
    unsigned long long Frames() const { return frames_; }
    double Seconds() const { return double(frames_) / settings_.fps; }
    encoder::Preset PresetOf(size_t track) const { return tracks_[track].preset; }
    const std::string &Video() const { return tracks_[0].out; }
    const std::string &Log() const { return tracks_[0].log; }
    Outcome Finish(const std::string &problem, const std::string &sound);
    void RemoveTemporary();

private:
    struct Track {
        std::string layer, out, part, muxed, log;
        std::string done;
        encoder::Preset preset;
        encoder::VideoPipe pipe;
        std::string problem;
    };
    bool HaveOwnFiles(std::string &error) const;
    bool HasSpace(std::string &error) const;
    bool FinishWriting(std::string &error);
    bool Complete(Track &track, const std::string &sound);
    static void RemovePart(const Track &track);
    void Note(bool publishing) const;
    Settings settings_;
    std::vector<Track> tracks_;
    std::vector<std::string> others_;
    std::vector<std::thread> writing_;
    unsigned long long frames_ = 0;
    bool open_ = false;
};

}
