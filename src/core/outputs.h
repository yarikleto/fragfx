#pragma once
#include "formats.h"
#include "layers.h"
#include <string>
#include <vector>

namespace outputs {

struct Picture {
    size_t layer;
    formats::Source source;
    bool operator==(const Picture &other) const { return layer == other.layer && source == other.source; }
};
struct Output {
    Picture picture;
    std::string layer, path;
    formats::Format format;
};
using List = std::vector<Output>;

constexpr size_t kUsual = 0, kMost = 12;

struct Wanted {
    formats::Names formats = {"h264"};
    formats::List own;
    int crf = 0;
    std::string speed;
};

enum class Sound { Video, File, Both, Off };
const std::vector<std::string> &SoundNames();
bool ReadSound(const std::string &name, Sound &sound);
std::string SoundFile(const std::string &video, const List &outputs, Sound sound);

formats::Source SourceOf(const layers::Layer &layer);
bool Fits(const layers::Layer &layer, const formats::List &own, std::string &error);
std::string StemOf(const std::string &video, const formats::Format &format);
bool Name(const std::string &file, const Wanted &wanted, std::string &video, std::string &error);
bool Make(const std::string &video, const layers::List &layers, const Wanted &wanted, List &outputs, std::string &error);

}
