// The files of one recording: the usual video, and a video or folder for each layer. No game dependencies.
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
    bool allOrNothing = false; // a recording that is not complete is of no use
    // With layers, a recording ends before the disk is full, so that ffmpeg can still complete the files. In bytes.
    unsigned long long spare = 500 << 20;
};

struct File {
    std::string layer, path; // layer: empty for the usual video
};

struct Outcome {
    std::string error; // empty if everything is complete
    std::vector<File> saved;
};

void Remove(const std::vector<File> &files);

class Take {
public:
    // Fails if one of the files exists already, or if two layers would have the same. Leaves nothing behind, also not
    // from a recording with the same name that has crashed.
    bool Prepare(const std::string &video, const layers::List &layers, const Settings &settings, std::string &error);
    // From here on, another program can clean up after a crash. `others`: more files to remove then.
    void Announce(const std::vector<std::string> &others);
    bool Open(int width, int height, std::string &error);
    bool IsOpen() const { return open_; }
    // One picture for each track: track 0 is the usual video, followed by the layers. They are written while the game
    // goes on, so a problem is told with the next frame, or by Finish.
    bool WriteFrame(const std::vector<encoder::Picture> &pictures, std::string &error);
    unsigned long long Frames() const { return frames_; }
    double Seconds() const { return double(frames_) / settings_.fps; }
    encoder::Preset PresetOf(size_t track) const { return tracks_[track].preset; }
    const std::string &Video() const { return tracks_[0].out; }
    const std::string &Log() const { return tracks_[0].log; }
    // Completes the files. `problem`: why the recording ended early. `sound`: a WAV for the usual video, or empty.
    Outcome Finish(const std::string &problem, const std::string &sound);
    void RemoveTemporary();

private:
    struct Track {
        std::string layer, out, part, muxed, log;
        std::string done; // the part or the muxed file, whichever is complete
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

} // namespace take
