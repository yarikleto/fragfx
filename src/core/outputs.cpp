#include "outputs.h"
#include <algorithm>
#include <strings.h>

namespace outputs {
namespace {

using formats::Format;
using formats::Source;

constexpr const char *kEndings[] = {"mp4", "mov", "mkv"};

bool EndsWith(const std::string &text, const std::string &ending) {
    return text.size() > ending.size() && !strcasecmp(text.c_str() + text.size() - ending.size(), ending.c_str());
}

std::string EndingOf(const Format &format) { return formats::IsPictures(format) ? "" : "." + format.ending; }

Format UsualFor(Source source, const Format &video) {
    if (source == Source::Distances) return formats::Distances();
    return source == Source::Colors ? video : *formats::Find({}, "prores4444");
}

Format VideoFormat(const std::string &name, const Wanted &wanted) {
    Format format = *formats::Find(wanted.own, name);
    if (format.name != "h264") return format;
    if (!wanted.speed.empty()) formats::Set(format.options, "-preset", wanted.speed);
    if (wanted.crf) formats::Set(format.options, "-crf", std::to_string(wanted.crf));
    return format;
}

void Add(List &outputs, const Output &like, const std::string &stem, const std::vector<Format> &all) {
    for (const Format &format : all) {
        Output output = like;
        output.format = format;
        if (like.picture.source == Source::Gray && formats::PixelsOf(format, Source::Gray).isRgb) output.picture.source = Source::FullGray;
        output.path = stem + (&format == &all[0] ? "" : " " + format.name) + EndingOf(format);
        outputs.push_back(output);
    }
}

}

std::string StemOf(const std::string &video, const Format &format) { return video.substr(0, video.size() - EndingOf(format).size()); }

Source SourceOf(const layers::Layer &layer) {
    if (layers::IsTransparent(layer)) return Source::Clear;
    if (layers::IsDepth(layer.kind)) return layer.exr ? Source::Distances : Source::Gray;
    return Source::Colors;
}

bool Fits(const layers::Layer &layer, const formats::List &own, std::string &error) {
    if (!formats::Exist(layer.formats, own, error)) return false;
    for (const std::string &name : layer.formats)
        if (layers::IsTransparent(layer) && !formats::KeepsTransparency(*formats::Find(own, name)))
            return error = "the format " + name + " has no transparency. Choose prores4444, lossless or png for the layer " + layer.name +
                           ", or give it a background, for example background black", false;
    return true;
}

const std::vector<std::string> &SoundNames() {
    static const std::vector<std::string> names = {"video", "file", "both", "off"};
    return names;
}

bool ReadSound(const std::string &name, Sound &sound) {
    const auto at = std::find(SoundNames().begin(), SoundNames().end(), name);
    if (at == SoundNames().end()) return false;
    return sound = Sound(at - SoundNames().begin()), true;
}

std::string SoundFile(const std::string &video, const List &outputs, Sound sound) {
    const bool hasVideo = std::any_of(outputs.begin(), outputs.end(), [](const Output &output) { return output.layer.empty() && !formats::IsPictures(output.format); });
    const bool isWanted = sound == Sound::File || sound == Sound::Both || (sound == Sound::Video && !hasVideo);
    return isWanted ? StemOf(video, outputs[0].format) + ".wav" : "";
}

bool Name(const std::string &file, const Wanted &wanted, std::string &video, std::string &error) {
    if (!formats::Exist(wanted.formats, wanted.own, error)) return false;
    const Format &format = *formats::Find(wanted.own, wanted.formats[0]);
    const std::string ending = "." + format.ending;
    if (EndsWith(file, ending)) return video = formats::IsPictures(format) ? file.substr(0, file.size() - ending.size()) : file, true;
    for (const char *other : kEndings)
        if (EndsWith(file, std::string(".") + other))
            return error = formats::IsPictures(format) ? format.name + " makes a folder with pictures. Leave out ." + other : format.name + " files must end in " + ending, false;
    return video = file + EndingOf(format), true;
}

bool Make(const std::string &video, const layers::List &layers, const Wanted &wanted, List &outputs, std::string &error) {
    outputs.clear();
    if (!formats::Exist(wanted.formats, wanted.own, error)) return false;
    std::vector<Format> all;
    for (const std::string &name : wanted.formats) all.push_back(VideoFormat(name, wanted));
    const std::string stem = StemOf(video, all[0]);
    Add(outputs, {{kUsual, Source::Colors}, "", "", {}}, stem, all);
    for (const layers::Layer &layer : layers) {
        if (!Fits(layer, wanted.own, error)) return false;
        const Source source = SourceOf(layer);
        std::vector<Format> chosen;
        for (const std::string &name : layer.formats) chosen.push_back(VideoFormat(name, wanted));
        if (chosen.empty()) chosen.push_back(UsualFor(source, all[0]));
        Add(outputs, {{size_t(&layer - layers.data()) + 1, source}, layer.name, "", {}}, stem + " " + layer.name, chosen);
    }
    if (outputs.size() <= kMost) return true;
    return error = "a recording can have at most " + std::to_string(kMost) + " files, but these are " + std::to_string(outputs.size()), false;
}

}
