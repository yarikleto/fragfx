#pragma once
#include "encoder.h"
#include "layers.h"
#include "outputs.h"
#include <string>
#include <thread>
#include <vector>

namespace take {

struct Settings {
    std::string ffmpeg;
    int fps = 60, slow = 1;
    outputs::Wanted wanted;
    outputs::Sound sound = outputs::Sound::Video;
    bool allOrNothing = false;
    unsigned long long spare = 500 << 20;
};

struct File {
    std::string layer, path;
    formats::Format format;
    std::string extra;
};

struct Outcome {
    std::string error;
    std::vector<File> saved;
};

void Remove(const std::vector<File> &files);

class Take {
public:
    static bool FindTake(std::string &video, const layers::List &layers, const Settings &settings, std::string &error);
    bool Prepare(const std::string &video, const layers::List &layers, const Settings &settings, std::string &error);
    bool Try(int width, int height, std::string &error);
    void Announce(const std::vector<std::string> &others);
    bool Open(int width, int height, std::string &error);
    bool IsOpen() const { return open_; }
    bool WriteFrame(const std::vector<encoder::Picture> &pictures, std::string &error);
    unsigned long long Frames() const { return frames_; }
    double Seconds() const { return double(frames_) / settings_.fps; }
    const std::vector<outputs::Picture> &Pictures() const { return pictures_; }
    size_t Files() const { return tracks_.size(); }
    const std::string &Video() const { return tracks_[0].output.path; }
    const std::string &Log() const { return tracks_[0].log; }
    Outcome Finish(const std::string &problem, const std::string &sound);
    void RemoveTemporary();

private:
    struct Track {
        outputs::Output output;
        std::string part, muxed, log, done;
        encoder::VideoPipe pipe;
        std::string problem;
    };
    struct Extra {
        std::string what, path, part, log;
    };
    bool Plan(const std::string &video, const layers::List &layers, const Settings &settings, std::string &error);
    std::string FirstTaken() const;
    bool HaveOwnFiles(std::string &error) const;
    bool HasSpace(std::string &error) const;
    bool FinishWriting(std::string &error);
    bool Complete(Track &track, const std::string &sound);
    std::string Told(const Track &track) const;
    static void RemovePart(const Track &track);
    void Note(bool publishing) const;
    Settings settings_;
    std::vector<Track> tracks_;
    std::vector<outputs::Picture> pictures_;
    std::vector<Extra> extras_;
    std::vector<std::string> others_;
    std::vector<std::thread> writing_;
    unsigned long long frames_ = 0;
    bool open_ = false;
};

}
