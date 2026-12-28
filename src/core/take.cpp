#include "take.h"
#include "note.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace take {
namespace {

constexpr const char *kSound = "sound", *kTake = "{take}";
constexpr int kMostTakes = 9999;

bool Exists(const std::string &path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0;
}

}

void Remove(const std::vector<File> &files) {
    for (const File &file : files)
        if (unlink(file.path.c_str())) encoder::RemovePictures(file.path, file.format, 1), rmdir(file.path.c_str());
}

bool Take::Plan(const std::string &video, const layers::List &layers, const Settings &settings, std::string &error) {
    outputs::List all;
    tracks_.clear();
    pictures_.clear();
    extras_.clear();
    if (!outputs::Make(video, layers, settings.wanted, all, error)) return error += ".", false;
    settings_ = settings;
    for (const outputs::Output &output : all) {
        Track track;
        track.output = output;
        track.part = output.path + ".part-video", track.muxed = output.path + ".part", track.log = output.path + ".part-log";
        tracks_.push_back(track);
        if (std::find(pictures_.begin(), pictures_.end(), output.picture) == pictures_.end()) pictures_.push_back(output.picture);
    }
    if (const std::string path = outputs::SoundFile(video, all, settings.sound); !path.empty()) extras_.push_back({kSound, path, path + ".part", path + ".part-log"});
    return true;
}

std::string Take::FirstTaken() const {
    for (const Track &track : tracks_)
        if (Exists(track.output.path)) return track.output.path;
    for (const Extra &extra : extras_)
        if (Exists(extra.path)) return extra.path;
    return "";
}

bool Take::FindTake(std::string &video, const layers::List &layers, const Settings &settings, std::string &error) {
    const size_t at = video.find(kTake);
    if (at == std::string::npos) return true;
    for (int number = 1; number <= kMostTakes; number++) {
        std::string name = video;
        name.replace(at, strlen(kTake), std::to_string(number));
        Take take;
        if (!take.Plan(name, layers, settings, error)) return false;
        if (take.FirstTaken().empty()) return video = name, true;
    }
    return error = "all takes up to " + std::to_string(kMostTakes) + " exist already.", false;
}

bool Take::Prepare(const std::string &video, const layers::List &layers, const Settings &settings, std::string &error) {
    if (!Plan(video, layers, settings, error)) return false;
    frames_ = 0;
    open_ = false;
    if (const std::string taken = FirstTaken(); !taken.empty()) return error = taken + " already exists.", false;
    RemoveTemporary();
    return HaveOwnFiles(error);
}

bool Take::Try(int width, int height, std::string &error) {
    static std::set<std::string> known;
    const encoder::Shape shape{width, height, settings_.fps};
    std::vector<std::pair<std::string, Track *>> untried;
    for (Track &track : tracks_) {
        const formats::Format &format = track.output.format;
        const std::string what = settings_.ffmpeg + " " + format.ending + " " + formats::Write(format.options) + " " + std::to_string(int(track.output.picture.source)) + " " +
                                 std::to_string(width) + "x" + std::to_string(height) + " " + std::to_string(settings_.fps);
        const bool isPlanned = std::any_of(untried.begin(), untried.end(), [&](const auto &other) { return other.first == what; });
        if (!isPlanned && !known.count(what)) untried.push_back({what, &track});
    }
    std::vector<std::thread> trying;
    for (auto &[what, track] : untried)
        trying.emplace_back([&, track = track] { encoder::Try(settings_.ffmpeg, track->part, track->muxed, track->log, shape, track->output.format, track->output.picture.source, track->problem); });
    for (std::thread &thread : trying) thread.join();
    for (auto &[what, track] : untried)
        if (track->problem.empty()) known.insert(what);
        else if (error.empty()) error = "the format " + track->output.format.name + " does not work: " + track->problem;
    for (Track &track : tracks_) track.problem.clear();
    RemoveTemporary();
    return error.empty();
}

bool Take::HaveOwnFiles(std::string &error) const {
    std::vector<std::pair<std::string, std::string>> wanted;
    for (const Track &track : tracks_) wanted.push_back({track.output.path, track.log});
    for (const Extra &extra : extras_) wanted.push_back({extra.path, extra.log});
    size_t created = 0;
    for (const auto &[path, log] : wanted) {
        const int file = open(log.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
        if (file < 0) {
            error = errno == EEXIST ? "two files would have the same name: " + path + ". Give the layer or the format another name." : "cannot create " + path + ": " + strerror(errno) + ".";
            break;
        }
        close(file);
        created++;
    }
    for (size_t i = 0; i < created; i++) unlink(wanted[i].second.c_str());
    return created == wanted.size();
}

void Take::Note(bool publishing) const {
    note::Files files;
    for (const Track &track : tracks_) {
        files.pictures.push_back({settings_.allOrNothing ? "" : track.output.path, track.part, track.muxed});
        files.others.push_back(track.log);
        if (publishing) files.others.push_back(track.output.path);
    }
    for (const Extra &extra : extras_) {
        files.others.push_back(extra.part), files.others.push_back(extra.log);
        if (publishing) files.others.push_back(extra.path);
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
        if (formats::IsPictures(track.output.format) && mkdir(track.part.c_str(), 0755) && errno != EEXIST)
            return error = "cannot create the folder " + track.output.path + ": " + strerror(errno), false;
        if (!track.pipe.Open(settings_.ffmpeg, track.part, track.log, {width, height, settings_.fps}, track.output.format, track.output.picture.source, error)) return false;
    }
    return true;
}

bool Take::HasSpace(std::string &error) const {
    struct statvfs disk;
    if (tracks_.size() == 1 || statvfs(tracks_[0].log.c_str(), &disk) || disk.f_bavail * (unsigned long long)(disk.f_frsize) >= settings_.spare) return true;
    return error = "the disk is almost full", false;
}

bool Take::WriteFrame(const std::vector<encoder::Picture> &pictures, std::string &error) {
    if (!FinishWriting(error) || !HasSpace(error)) return false;
    for (Track &track : tracks_)
        writing_.emplace_back([&track, picture = pictures[size_t(std::find(pictures_.begin(), pictures_.end(), track.output.picture) - pictures_.begin())]] { track.pipe.Write(picture.data.get(), picture.size, track.problem); });
    frames_++;
    return true;
}

bool Take::FinishWriting(std::string &error) {
    for (std::thread &thread : writing_) thread.join();
    writing_.clear();
    for (const Track &track : tracks_)
        if (!track.problem.empty()) return error = Told(track), false;
    return true;
}

std::string Take::Told(const Track &track) const {
    const auto isSame = [&](const Track &other) { return other.output.layer == track.output.layer; };
    std::string who = track.output.layer.empty() ? "" : "layer " + track.output.layer;
    if (std::count_if(tracks_.begin(), tracks_.end(), isSame) > 1) who += (who.empty() ? "format " : ", format ") + track.output.format.name;
    return (who.empty() ? "" : who + ": ") + track.problem;
}

bool Take::Complete(Track &track, const std::string &sound) {
    const formats::Format &format = track.output.format;
    track.done = track.part;
    if (formats::IsPictures(format)) return encoder::RemovePictures(track.part, format, frames_ + 1), true;
    if (!track.output.layer.empty() && format.ending != "mp4") return true;
    const bool muxed = encoder::Mux(settings_.ffmpeg, track.part, sound, track.muxed, track.log, Seconds(), settings_.slow, format, track.problem);
    if (muxed) track.done = track.muxed;
    unlink((muxed ? track.part : track.muxed).c_str());
    return muxed;
}

void Take::RemovePart(const Track &track) {
    if (formats::IsPictures(track.output.format)) encoder::RemovePictures(track.part, track.output.format, 1), rmdir(track.part.c_str());
    else unlink(track.part.c_str());
}

Outcome Take::Finish(const std::string &problem, const std::string &sound) {
    struct Made {
        std::string done;
        File file;
    };
    Outcome outcome;
    outcome.error = problem;
    if (std::string late; !FinishWriting(late) && problem.empty()) outcome.error = late;
    auto fail = [&](const std::string &why) {
        if (outcome.error.empty()) outcome.error = why;
    };
    for (const Track &track : tracks_)
        if (!track.problem.empty()) RemovePart(track);
    for (Track &track : tracks_)
        if (track.pipe.IsOpen() && !track.pipe.Close(track.problem)) fail(Told(track)), RemovePart(track);
    if (outcome.error.empty() && !frames_) outcome.error = "no frames were rendered";
    std::string extraProblem;
    auto failExtra = [&](const std::string &why) {
        if (settings_.allOrNothing) fail(why);
        else if (extraProblem.empty()) extraProblem = why;
    };
    auto isLost = [&] { return !outcome.error.empty() && (settings_.allOrNothing || tracks_.size() == 1 || !frames_); };
    std::vector<Made> ready;
    const bool intoVideo = settings_.sound == outputs::Sound::Video || settings_.sound == outputs::Sound::Both;
    for (Track &track : tracks_) {
        if (isLost() || !track.problem.empty()) continue;
        if (!Complete(track, track.output.layer.empty() && intoVideo ? sound : "")) fail(Told(track)), track.problem.clear();
        ready.push_back({track.done, {track.output.layer, track.output.path, track.output.format, ""}});
    }
    for (const Extra &extra : extras_) {
        std::string why;
        if (isLost() || sound.empty()) continue;
        if (encoder::SaveSound(settings_.ffmpeg, sound, extra.part, extra.log, Seconds(), settings_.slow, why)) ready.push_back({extra.part, {"", extra.path, {}, extra.what}});
        else failExtra(extra.what + ": " + why);
    }
    for (const Made &made : ready)
        if (Exists(made.file.path)) outcome.error = made.file.path + " was created by something else meanwhile";
    if (settings_.allOrNothing && !isLost()) Note(true);
    for (auto made = ready.rbegin(); made != ready.rend() && !isLost(); made++) {
        if (Exists(made->file.path)) continue;
        if (!rename(made->done.c_str(), made->file.path.c_str())) outcome.saved.insert(outcome.saved.begin(), made->file);
        else if (const std::string why = made->file.path + ": " + strerror(errno); made->file.extra.empty()) fail(why);
        else failExtra(why);
    }
    if (isLost()) {
        Remove(outcome.saved);
        outcome.saved.clear();
    }
    if (!extraProblem.empty()) fail(extraProblem);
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
    for (const Extra &extra : extras_) unlink(extra.part.c_str()), unlink(extra.log.c_str());
    note::Remove();
}

}
