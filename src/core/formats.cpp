#include "formats.h"
#include "../platform/hevc.h"
#include "text.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

namespace formats {
namespace {

constexpr size_t kLongestName = 20, kLongestValue = 32;
const Names kVideos = {"mp4", "mov", "mkv"}, kPictures = {"png", "tga", "bmp", "tiff"}, kReserved = {"default", "off", "all", "none"};
const std::string kVideoEncoder = "-c:v", kSoundEncoder = "-c:a", kPixels = "-pix_fmt", kProfile = "-profile:v";
const Names kOptions = {"-c:v", "-crf", "-qp", "-q:v", "-b:v", "-maxrate", "-bufsize", "-preset", "-tune", "-profile:v", "-level", "-pix_fmt",
                        "-g", "-bf", "-pred", "-compression_level", "-tag:v", "-c:a", "-b:a"};
const std::pair<const char *, const char *> kOtherSpellings[] = {{"-vcodec", "-c:v"}, {"-codec:v", "-c:v"}, {"-acodec", "-c:a"}, {"-codec:a", "-c:a"},
                                                                 {"-vb", "-b:v"}, {"-ab", "-b:a"}, {"-qscale:v", "-q:v"}, {"-vtag", "-tag:v"},
                                                                 {"-profile", "-profile:v"}, {"-level:v", "-level"}, {"-g:v", "-g"}, {"-bf:v", "-bf"}};
const Names kSoundEncoders = {"aac", "alac", "flac", "libmp3lame", "libopus", "pcm_s16le", "pcm_s24le"};

const Pixels kKnownPixels[] = {
    {"yuv420p", false, false}, {"yuv422p", false, false}, {"yuv444p", false, false}, {"nv12", false, false}, {"nv16", false, false},
    {"yuv420p10le", false, false}, {"yuv422p10le", false, false}, {"yuv444p10le", false, false}, {"p010le", false, false}, {"p210le", false, false},
    {"yuv420p12le", false, false}, {"yuv422p12le", false, false}, {"yuv444p12le", false, false}, {"yuv444p16le", false, false},
    {"yuva420p", false, true}, {"yuva422p", false, true}, {"yuva444p", false, true}, {"yuva420p10le", false, true}, {"yuva422p10le", false, true},
    {"yuva444p10le", false, true}, {"yuva444p12le", false, true}, {"yuva444p16le", false, true},
    {"rgb24", true, false}, {"bgr24", true, false}, {"bgr0", true, false}, {"gbrp", true, false}, {"gbrp10le", true, false}, {"gbrp12le", true, false},
    {"rgb48be", true, false}, {"rgb48le", true, false}, {"gray16be", true, false}, {"gray16le", true, false},
    {"rgba", true, true}, {"bgra", true, true}, {"argb", true, true}, {"gbrap", true, true}, {"gbrap10le", true, true}, {"gbrap12le", true, true},
    {"rgba64be", true, true}, {"rgba64le", true, true}};

struct Encoder {
    const char *name, *picture, *colors, *clear, *gray;
};
const Encoder kEncoders[] = {
    {"libx264", "", "yuv420p", "", "yuv420p"},
    {"libx264rgb", "", "bgr0", "", "bgr0"},
    {"libx265", "", "yuv420p", "", "yuv420p"},
    {"libsvtav1", "", "yuv420p", "", "yuv420p"},
    {"libvpx-vp9", "", "yuv420p", "", "yuv420p"},
    {"h264_videotoolbox", "", "yuv420p", "", "yuv420p"},
    {"hevc_videotoolbox", "", "yuv420p", "", "yuv420p"},
    {"prores_ks", "", "yuv422p10le", "", "yuv422p10le"},
    {"dnxhd", "", "yuv422p", "", "yuv422p"},
    {"ffv1", "", "bgr0", "rgba64le", "gray16le"},
    {"utvideo", "", "gbrp", "gbrap", "gbrp"},
    {"qtrle", "", "rgb24", "argb", "rgb24"},
    {"png", "png", "rgb24", "rgba64be", "gray16be"},
    {"targa", "tga", "bgr24", "bgra", "bgr24"},
    {"bmp", "bmp", "bgr24", "", "bgr24"},
    {"tiff", "tiff", "rgb24", "rgba64le", "gray16le"},
};
constexpr Encoder kFullProRes = {"prores_ks", "", "yuv444p10le", "yuva444p10le", "yuv444p10le"};

bool Has(const Names &names, const std::string &name) { return std::find(names.begin(), names.end(), name) != names.end(); }

std::string Small(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(tolower(c)); });
    return text;
}

const Encoder *EncoderNamed(const std::string &name) {
    const auto at = std::find_if(std::begin(kEncoders), std::end(kEncoders), [&](const Encoder &encoder) { return name == encoder.name; });
    return at == std::end(kEncoders) ? nullptr : at;
}
const Encoder *EncoderForPictures(const std::string &ending) {
    const auto at = std::find_if(std::begin(kEncoders), std::end(kEncoders), [&](const Encoder &encoder) { return ending == encoder.picture; });
    return at == std::end(kEncoders) ? nullptr : at;
}
const Encoder &EncoderOf(const Format &format) {
    const std::string profile = Value(format.options, kProfile);
    const Encoder &encoder = *EncoderNamed(Value(format.options, kVideoEncoder));
    return !strcmp(encoder.name, kFullProRes.name) && Has({"4", "5", "4444", "4444xq"}, profile) ? kFullProRes : encoder;
}

const Pixels *PixelsNamed(const std::string &name) {
    const auto at = std::find_if(std::begin(kKnownPixels), std::end(kKnownPixels), [&](const Pixels &pixels) { return name == pixels.name; });
    return at == std::end(kKnownPixels) ? nullptr : at;
}

Names EncoderNames(bool forPictures) {
    Names names;
    for (const Encoder &encoder : kEncoders)
        if (bool(*encoder.picture) == forPictures) names.push_back(encoder.name);
    return names;
}
Names PixelNames() {
    Names names;
    for (const Pixels &pixels : kKnownPixels) names.push_back(pixels.name);
    return names;
}

std::string UsualSpelling(const std::string &option) {
    for (const auto &[other, usual] : kOtherSpellings)
        if (option == other) return usual;
    return option;
}

bool IsValue(const std::string &value) {
    const bool startsRight = value[0] != '-' || (value.size() > 1 && isdigit(static_cast<unsigned char>(value[1])));
    return startsRight && value.size() <= kLongestValue && std::all_of(value.begin(), value.end(), [](unsigned char c) {
        return c > 0x20 && c < 0x80 && (isalnum(c) || strchr("._+-", c));
    });
}

bool IsKnownValue(const std::string &option, const std::string &value, const std::string &ending, std::string &error) {
    const Names encoders = EncoderNames(Has(kPictures, ending));
    if (option == kVideoEncoder && !Has(encoders, value)) return error = "-c:v must be one of: " + Join(encoders) + ", not '" + value + "'", false;
    if (option == kSoundEncoder && !Has(kSoundEncoders, value)) return error = "-c:a must be one of: " + Join(kSoundEncoders) + ", not '" + value + "'", false;
    if (option == kPixels && !Has(PixelNames(), value)) return error = "-pix_fmt must be one of: " + Join(PixelNames()) + ", not '" + value + "'", false;
    return true;
}

bool ReadOptions(const std::string &text, const std::string &ending, Options &options, std::string &error) {
    std::istringstream in(text);
    std::string option, value;
    while (in >> option) {
        const std::string shown = text::Readable(option.substr(0, 60)), usual = UsualSpelling(option);
        if (option[0] != '-') return error = "'" + shown + "' is not an option. Each option starts with - and has one value, like -crf 20", false;
        if (!Has(kOptions, usual)) return error = shown + " is not allowed. A format can only have options for quality: " + Join(kOptions), false;
        if (!(in >> value)) return error = shown + " needs a value", false;
        if (!IsValue(value)) return error = "the value of " + shown + " must be at most 32 letters, digits or signs of . _ + -", false;
        if (!IsKnownValue(usual, value, ending, error)) return false;
        Set(options, usual, value);
    }
    return true;
}

bool IsName(const std::string &name) {
    return !name.empty() && name.size() <= kLongestName && isalpha(static_cast<unsigned char>(name[0])) &&
           std::all_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x80 && (isalnum(c) || c == '-' || c == '_'); });
}

bool Complete(Format &format, std::string &error) {
    if (const Encoder *encoder = EncoderForPictures(format.ending)) {
        const std::string chosen = Value(format.options, kVideoEncoder);
        if (!chosen.empty() && chosen != encoder->name) return error = "pictures with the ending " + format.ending + " need -c:v " + encoder->name, false;
        if (chosen.empty()) format.options.insert(format.options.begin(), {kVideoEncoder, encoder->name});
        for (const char *sound : {"-c:a", "-b:a"})
            if (!Value(format.options, sound).empty()) return error = std::string("pictures have no sound, so they cannot have ") + sound, false;
    }
    if (Value(format.options, kVideoEncoder).empty()) return error = "the options need an encoder, for example -c:v libx264", false;
    return true;
}

Format Make(const std::string &name, const std::string &ending, const std::string &options) {
    Format format{name, ending, {}};
    std::istringstream in(options);
    for (std::string option, value; in >> option >> value;) format.options.push_back({option, value});
    return format;
}

std::string From(const std::vector<std::string> &words, size_t first) {
    std::string all;
    for (size_t i = first; i < words.size(); i++) all += (i > first ? " " : "") + words[i];
    return all;
}

int Place(const List &own, const std::string &name, std::string &error) {
    for (size_t i = 0; i < own.size(); i++)
        if (own[i].name == name) return int(i);
    if (Find({}, name)) error = "the format " + name + " is built in and stays as it is. Add one with another name";
    else error = "there is no own format '" + text::Readable(name) + "'";
    return -1;
}

}

const List &BuiltIn() {
    static const List list = {Make("h264", "mp4", "-c:v libx264 -preset fast -crf 16"),
                              Make("prores", "mov", "-c:v prores_ks -profile:v 3"),
                              Make("hevc", "mp4", platform::HevcOptions()),
                              Make("prores4444", "mov", "-c:v prores_ks -profile:v 4"),
                              Make("lossless", "mkv", "-c:v ffv1 -level 3"),
                              Make("png", "png", "-c:v png -pred mixed")};
    return list;
}

const Format &Distances() {
    static const Format format = Make("exr", "exr", "-c:v exr -format float -compression zip16");
    return format;
}

const Format *Find(const List &own, const std::string &name) {
    for (const List *list : {&BuiltIn(), &own})
        for (const Format &format : *list)
            if (format.name == name) return &format;
    return nullptr;
}

Names NamesOf(const List &own) {
    Names names;
    for (const List *list : {&BuiltIn(), &own})
        for (const Format &format : *list) names.push_back(format.name);
    return names;
}

std::string Join(const Names &words) {
    std::string all;
    for (const std::string &word : words) all += (all.empty() ? "" : ", ") + word;
    return all;
}

bool Edit(List &own, const std::vector<std::string> &words, std::string &error) {
    const std::string verb = words.empty() ? "" : words[0];
    error.clear();
    if (verb == "add" && words.size() >= 4) {
        Format format{Small(words[1]), Small(words[2]), {}};
        if (format.ending[0] == '.') format.ending.erase(0, 1);
        if (!IsName(format.name) || Has(kReserved, format.name))
            return error = "'" + text::Readable(words[1]) + "' cannot be the name of a format. It needs 1 to 20 letters, digits, - or _, and starts with a letter", false;
        if (Find({}, format.name)) return error = "the name " + format.name + " is built in. Choose another name", false;
        if (Find(own, format.name)) return error = "there is already a format " + format.name + ". Change it with format edit, or remove it first", false;
        if (!Has(kVideos, format.ending) && !Has(kPictures, format.ending))
            return error = "the ending must be one of: " + Join(kVideos) + ", or for single pictures " + Join(kPictures), false;
        if (own.size() == kMostOwn) return error = "there can be at most " + std::to_string(kMostOwn) + " own formats", false;
        if (!ReadOptions(From(words, 3), format.ending, format.options, error) || !Complete(format, error)) return false;
        return own.push_back(format), true;
    }
    if (verb == "edit" && words.size() >= 3) {
        const int place = Place(own, Small(words[1]), error);
        if (place < 0) return false;
        const bool adds = words[2] == "+";
        if (adds && words.size() == 3) return false;
        Format changed = own[size_t(place)];
        if (!adds) changed.options.clear();
        if (!ReadOptions(From(words, adds ? 3 : 2), changed.ending, changed.options, error) || !Complete(changed, error)) return false;
        return own[size_t(place)] = changed, true;
    }
    if (verb == "remove" && words.size() == 2) {
        const int place = Place(own, Small(words[1]), error);
        return place >= 0 && (own.erase(own.begin() + place), true);
    }
    return false;
}

bool Read(List &own, const std::string &line, std::string &error) {
    std::istringstream in(line);
    std::vector<std::string> words = {"add"};
    for (std::string word; in >> word;) words.push_back(word);
    if (Edit(own, words, error)) return true;
    if (error.empty()) error = "a format needs a name, an ending and options";
    return false;
}

bool ReadNames(const std::string &text, Names &names, std::string &error) {
    names.clear();
    std::istringstream in(text + ",");
    for (std::string name; std::getline(in, name, ',');) {
        name = Small(name);
        if (!IsName(name) || Has(kReserved, name)) return error = "'" + text::Readable(name.substr(0, 60)) + "' is not the name of a format", false;
        if (Has(names, name)) return error = "the format " + name + " is there twice", false;
        names.push_back(name);
    }
    if (names.size() > kMostForPicture) return error = "there can be at most " + std::to_string(kMostForPicture) + " formats at once", false;
    return true;
}

std::string WriteNames(const Names &names) {
    std::string text;
    for (const std::string &name : names) text += (text.empty() ? "" : ",") + name;
    return text;
}

bool Exist(const Names &names, const List &own, std::string &error) {
    for (const std::string &name : names)
        if (!Find(own, name)) return error = "unknown format '" + name + "'. There are: " + Join(NamesOf(own)), false;
    return true;
}

std::string Write(const Options &options) {
    std::string text;
    for (const auto &[option, value] : options) text += (text.empty() ? "" : " ") + option + " " + value;
    return text;
}
std::string Write(const Format &format) { return format.name + " " + format.ending + " " + Write(format.options); }

std::string Value(const Options &options, const std::string &option) {
    const auto at = std::find_if(options.begin(), options.end(), [&](const auto &has) { return has.first == option; });
    return at == options.end() ? "" : at->second;
}

void Set(Options &options, const std::string &option, const std::string &value) {
    const auto at = std::find_if(options.begin(), options.end(), [&](const auto &has) { return has.first == option; });
    if (at == options.end()) options.push_back({option, value});
    else at->second = value;
}

bool IsPictures(const Format &format) { return !Has(kVideos, format.ending); }

bool KeepsTransparency(const Format &format) {
    const Pixels *chosen = PixelsNamed(Value(format.options, kPixels));
    return chosen ? chosen->hasAlpha : *EncoderOf(format).clear != 0;
}

const Pixels &PixelsOf(const Format &format, Source source) {
    if (const Pixels *chosen = PixelsNamed(Value(format.options, kPixels))) return *chosen;
    const Encoder &encoder = EncoderOf(format);
    const char *name = source == Source::Clear ? encoder.clear : source == Source::Gray || source == Source::FullGray ? encoder.gray : encoder.colors;
    return *PixelsNamed(*name ? name : encoder.colors);
}

}
