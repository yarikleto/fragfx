#pragma once
#include <string>
#include <utility>
#include <vector>

namespace formats {

using Options = std::vector<std::pair<std::string, std::string>>;
struct Format {
    std::string name, ending;
    Options options;
    bool operator==(const Format &other) const { return name == other.name && ending == other.ending && options == other.options; }
};
using List = std::vector<Format>;
using Names = std::vector<std::string>;

enum class Source { Colors, Clear, Gray, FullGray, Distances };

struct Pixels {
    const char *name;
    bool isRgb, hasAlpha;
};

constexpr size_t kMostOwn = 32, kMostForPicture = 4;

const List &BuiltIn();
const Format &Distances();
const Format *Find(const List &own, const std::string &name);
Names NamesOf(const List &own);
std::string Join(const Names &words);

bool Edit(List &own, const std::vector<std::string> &words, std::string &error);
bool Read(List &own, const std::string &line, std::string &error);
bool ReadNames(const std::string &text, Names &names, std::string &error);
std::string WriteNames(const Names &names);
bool Exist(const Names &names, const List &own, std::string &error);
std::string Write(const Options &options);
std::string Write(const Format &format);
std::string Value(const Options &options, const std::string &option);
void Set(Options &options, const std::string &option, const std::string &value);

bool IsPictures(const Format &format);
bool KeepsTransparency(const Format &format);
const Pixels &PixelsOf(const Format &format, Source source);

}
