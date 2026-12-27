#include "take.h"
#include "layerpictures.h"
#include "note.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace take {
namespace {

bool Exists(const std::string &path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0;
}

std::string PictureIn(const std::string &folder, unsigned long long number) {
    char name[32];
    snprintf(name, sizeof name, "/%06llu.exr", number);
    return folder + name;
}

std::string Told(const std::string &layer, const std::string &problem) { return (layer.empty() ? "" : "layer " + layer + ": ") + problem; }

void RemovePictures(const std::string &folder, unsigned long long first) {
    while (!unlink(PictureIn(folder, first).c_str())) first++;
}

} // namespace

void Remove(const std::vector<File> &files) {
    for (const File &file : files)
        if (unlink(file.path.c_str())) RemovePictures(file.path, 1), rmdir(file.path.c_str());
}

bool Take::Prepare(const std::string &video, const layers::List &layers, const Settings &settings, std::string &error) {
    settings_ = settings;
    frames_ = 0;
    open_ = false;
    tracks_.clear();
    auto add = [&](const std::string &layer, const std::string &out, encoder::Preset preset) {
        Track track;
        track.layer = layer, track.out = out, track.preset = preset;
        track.part = out + ".part-video", track.muxed = out + ".part", track.log = out + ".part-log";
        tracks_.push_back(track);
    };
    add("", video, settings.preset);
    for (const layers::Layer &layer : layers) add(layer.name, layers::FileOf(layer, video), layerpictures::PresetOf(layer, settings.preset));
    for (const Track &track : tracks_)
        if (Exists(track.out)) return error = track.out + " already exists.", false;
    RemoveTemporary();
    return HaveOwnFiles(error);
}

// Only the disk knows which names are the same: most disks of a Mac take upper and lower case for one name.
bool Take::HaveOwnFiles(std::string &error) const {
    std::vector<std::string> created;
    for (const Track &track : tracks_) {
        const int file = open(track.log.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
        if (file < 0) {
            error = errno == EEXIST ? "two layers would have the same file: " + track.out + ". Give one of them another name."
                                    : "cannot create " + track.out + ": " + strerror(errno) + ".";
            break;
        }
        close(file);
        created.push_back(track.log);
    }
    for (const std::string &log : created) unlink(log.c_str());
    return created.size() == tracks_.size();
}

// The files that are named as videos are saved after a crash. For a recording that is of no use then, those that are
// complete already are removed too.
void Take::Note(bool publishing) const {
    note::Files files;
    for (const Track &track : tracks_) {
        files.pictures.push_back({settings_.allOrNothing ? "" : track.out, track.part, track.muxed});
        files.others.push_back(track.log);
        if (publishing) files.others.push_back(track.out);
    }
    files.others.insert(files.others.end(), others_.begin(), others_.end());
    note::Write(files);
}

void Take::Announce(const std::vector<std::string> &others) {
    others_ = others;
    Note(false);
}

bool Take::Open(int width, int height, std::string &error) {
    open_ = true;
    for (Track &track : tracks_) {
        if (track.preset == encoder::Preset::Exr && mkdir(track.part.c_str(), 0755) && errno != EEXIST)
            return error = "cannot create the folder " + track.out + ": " + strerror(errno), false;
        if (!track.pipe.Open(settings_.ffmpeg, track.part, track.log, width, height, settings_.fps, track.preset, settings_.quality, error)) return false;
    }
    return true;
}

bool Take::HasSpace(std::string &error) const {
    struct statvfs disk;
    if (tracks_.size() == 1 || statvfs(tracks_[0].log.c_str(), &disk) || disk.f_bavail * (unsigned long long)(disk.f_frsize) >= settings_.spare) return true;
    return error = "the disk is almost full", false;
}

// A pipe takes a picture in many small parts, so writing to one after the other would be mostly waiting.
bool Take::WriteFrame(const std::vector<encoder::Picture> &pictures, std::string &error) {
    if (!FinishWriting(error) || !HasSpace(error)) return false;
    for (size_t i = 0; i < tracks_.size(); i++)
        writing_.emplace_back([&track = tracks_[i], picture = pictures[i]] { track.pipe.Write(picture.data.get(), picture.size, track.problem); });
    frames_++;
    return true;
}

bool Take::FinishWriting(std::string &error) {
    for (std::thread &thread : writing_) thread.join();
    writing_.clear();
    for (const Track &track : tracks_)
        if (!track.problem.empty()) return error = Told(track.layer, track.problem), false;
    return true;
}

// The other copy is removed at once, because it can be large. Fails with a file that is good, but has no sound.
bool Take::Complete(Track &track, const std::string &sound) {
    track.done = track.part;
    if (track.preset == encoder::Preset::Exr) RemovePictures(track.part, frames_ + 1);
    if (!track.layer.empty() && track.preset != encoder::Preset::H264) return true;
    const bool muxed = encoder::Mux(settings_.ffmpeg, track.part, sound, track.muxed, track.log, Seconds(), settings_.slow, track.preset, track.problem);
    if (muxed) track.done = track.muxed;
    unlink((muxed ? track.part : track.muxed).c_str());
    return muxed;
}

void Take::RemovePart(const Track &track) {
    if (track.preset == encoder::Preset::Exr) RemovePictures(track.part, 1), rmdir(track.part.c_str());
    else unlink(track.part.c_str());
}

Outcome Take::Finish(const std::string &problem, const std::string &sound) {
    Outcome outcome;
    outcome.error = problem;
    if (std::string late; !FinishWriting(late) && problem.empty()) outcome.error = late;
    auto fail = [&](const Track &track) {
        if (outcome.error.empty()) outcome.error = Told(track.layer, track.problem);
    };
    // What is of no use goes first: on a full disk the others need the space.
    for (const Track &track : tracks_)
        if (!track.problem.empty()) RemovePart(track);
    for (Track &track : tracks_)
        if (track.pipe.IsOpen() && !track.pipe.Close(track.problem)) fail(track), RemovePart(track);
    if (outcome.error.empty() && !frames_) outcome.error = "no frames were rendered";
    // Without layers, a recording that failed has nothing to keep.
    auto isLost = [&] { return !outcome.error.empty() && (settings_.allOrNothing || tracks_.size() == 1 || !frames_); };
    std::vector<Track *> ready;
    for (Track &track : tracks_) {
        if (isLost() || !track.problem.empty()) continue;
        if (!Complete(track, track.layer.empty() ? sound : "")) fail(track), track.problem.clear();
        ready.push_back(&track);
    }
    for (Track *track : ready)
        if (Exists(track->out)) track->problem = track->out + " was created by something else meanwhile", outcome.error = track->problem;
    if (settings_.allOrNothing && !isLost()) Note(true);
    // The usual video comes last: when it is there, everything is.
    for (auto it = ready.rbegin(); it != ready.rend() && !isLost(); it++) {
        Track &track = **it;
        if (!track.problem.empty()) continue;
        if (!rename(track.done.c_str(), track.out.c_str())) outcome.saved.insert(outcome.saved.begin(), {track.layer, track.out});
        else track.problem = strerror(errno), fail(track);
    }
    if (isLost()) {
        Remove(outcome.saved);
        outcome.saved.clear();
    }
    RemoveTemporary();
    return outcome;
}

void Take::RemoveTemporary() {
    std::string ignored;
    FinishWriting(ignored);
    for (Track &track : tracks_) {
        if (track.pipe.IsOpen()) track.pipe.Close(ignored);
        RemovePart(track);
        unlink(track.muxed.c_str());
        unlink(track.log.c_str());
    }
    note::Remove();
}

} // namespace take
