#include "outputs.h"
#include "shutter.h"
#include <sstream>

using Fail = void (*)(void *context, const char *problem);
using AddFormat = void (*)(void *context, const char *name, const char *ending, const char *options, bool isBuiltIn, bool isPictures, bool isClear);
using AddFile = void (*)(void *context, const char *layer, const char *file);

static bool ReadOwn(const std::string &lines, formats::List &own, std::string &error) {
    std::istringstream in(lines);
    for (std::string line; std::getline(in, line);) {
        if (formats::Read(own, line, error)) continue;
        error = "the format " + line.substr(0, line.find(' ')) + ": " + error;
        return false;
    }
    return true;
}

extern "C" void fragfx_read_formats(const char *lines, void *context, AddFormat add, Fail fail) {
    formats::List own;
    std::string error;
    if (!ReadOwn(lines, own, error)) return fail(context, error.c_str());
    for (const formats::List *list : {&formats::BuiltIn(), const_cast<const formats::List *>(&own)})
        for (const formats::Format &format : *list)
            add(context, format.name.c_str(), format.ending.c_str(), formats::Write(format.options).c_str(), list != &own, formats::IsPictures(format),
                formats::KeepsTransparency(format));
}

extern "C" void fragfx_list_files(const char *video, const char *names, const char *own, const char *sound, const char *layerLines, void *context, AddFile add, Fail fail) {
    outputs::Wanted wanted;
    outputs::List outputs;
    outputs::Sound choice = outputs::Sound::Video;
    layers::List all;
    std::string error, named;
    std::istringstream in(layerLines);
    for (std::string line; std::getline(in, line);)
        if (!layers::Read(all, line, error)) return fail(context, error.c_str());
    if (!outputs::ReadSound(sound, choice)) return fail(context, ("sound must be one of: " + formats::Join(outputs::SoundNames())).c_str());
    const bool isGood = ReadOwn(own, wanted.own, error) && formats::ReadNames(names, wanted.formats, error) && outputs::Name(video, wanted, named, error) &&
                        outputs::Make(named, layers::Recorded(all), wanted, outputs, error);
    if (!isGood) return fail(context, error.c_str());
    for (const outputs::Output &output : outputs) add(context, output.layer.c_str(), output.path.c_str());
    if (const std::string file = outputs::SoundFile(named, outputs, choice); !file.empty()) add(context, "", file.c_str());
}

extern "C" void fragfx_check_blur(int samples, double degrees, double trail, int picturesPerSecond, void *context, Fail fail) {
    const shutter::Blur blur{samples, degrees, trail};
    std::string error;
    if (!shutter::Check(blur, error) || !shutter::Fits(blur, picturesPerSecond, error)) fail(context, error.c_str());
}
