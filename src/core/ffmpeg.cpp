#include "ffmpeg.h"
#include "soundtrack.h"

namespace ffmpeg {
namespace {

using formats::Format;
using formats::Pixels;
using formats::Source;

const char *InputOf(const Format &format, Source source) {
    if (source == Source::Clear) return "rgba64le";
    if (source == Source::Gray) return "gray10le";
    if (source == Source::FullGray) return "gray16le";
    if (source == Source::Distances) return "grayf32le";
    return formats::PixelsOf(format, source).hasAlpha ? "bgr0" : "bgra";
}

std::string FiltersFor(const Format &format, Source source) {
    if (source == Source::Distances) return "vflip";
    const Pixels &pixels = formats::PixelsOf(format, source);
    if (pixels.isRgb) return std::string("vflip") + (source == Source::FullGray ? ",setparams=range=pc" : "") + ",format=" + pixels.name;
    const std::string padding = source == Source::Clear ? ":color=black@0" : "";
    const std::string scaling = source == Source::Gray ? "in_range=pc:out_range=pc" : "out_color_matrix=bt709:out_range=tv";
    return "vflip,pad=ceil(iw/2)*2:ceil(ih/2)*2" + padding + ",scale=" + scaling + ",format=" + pixels.name +
           ",setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709";
}

const char *ContainerOf(const Format &format) { return format.ending == "mkv" ? "matroska" : format.ending.c_str(); }

bool IsForSound(const std::string &option) { return option == "-c:a" || option == "-b:a"; }

void AddOptions(Arguments &args, const Format &format, bool forSound) {
    for (const auto &[option, value] : format.options)
        if (IsForSound(option) == forSound && option != "-pix_fmt") args.insert(args.end(), {option, value});
}

void AddSlowing(Arguments &args, int slow) {
    const std::string rate = std::to_string(soundtrack::kSampleRate);
    if (slow > 1) args.insert(args.end(), {"-af", "asetrate=" + rate + "/" + std::to_string(slow) + ",aresample=" + rate});
}

std::string Escaped(const std::string &path) {
    std::string escaped;
    for (char c : path) escaped += c == '%' ? "%%" : std::string(1, c);
    return escaped;
}

}

Arguments ForVideo(const std::string &ffmpeg, const std::string &out, const Shape &shape, const Format &format, Source source) {
    Arguments args = {
        ffmpeg, "-hide_banner", "-loglevel", "error", "-nostats", "-n",
        "-f", "rawvideo", "-pixel_format", InputOf(format, source),
        "-video_size", std::to_string(shape.width) + "x" + std::to_string(shape.height),
        "-framerate", std::to_string(shape.fps), "-i", "pipe:0", "-vf", FiltersFor(format, source)};
    AddOptions(args, format, false);
    if (formats::Value(format.options, "-c:v") == "prores_ks") args.insert(args.end(), {"-vendor", "apl0"});
    if (formats::IsPictures(format)) {
        args.insert(args.end(), {"-f", "image2", Escaped(out) + "/%06d." + format.ending});
    } else {
        if (!formats::PixelsOf(format, source).isRgb)
            args.insert(args.end(), {"-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv"});
        args.insert(args.end(), {"-f", format.ending == "mkv" ? "matroska" : "mov", out});
    }
    return args;
}

Arguments ForSound(const std::string &ffmpeg, const std::string &wav, const std::string &out, double seconds, int slow) {
    Arguments args = {ffmpeg, "-hide_banner", "-loglevel", "error", "-nostats", "-n", "-f", "wav", "-i", wav};
    AddSlowing(args, slow);
    args.insert(args.end(), {"-t", std::to_string(seconds), "-c:a", "pcm_s16le", "-f", "wav", out});
    return args;
}

Arguments ForCompleting(const std::string &ffmpeg, const std::string &video, const std::string &wav, const std::string &out, double seconds, int slow, const Format &format) {
    Arguments args = {ffmpeg, "-hide_banner", "-loglevel", "error", "-nostats", "-n", "-i", video};
    if (wav == kSilence) args.insert(args.end(), {"-f", "lavfi", "-i", "anullsrc=r=44100:cl=stereo", "-map", "0:v", "-map", "1:a"});
    else if (!wav.empty()) args.insert(args.end(), {"-f", "wav", "-i", wav, "-map", "0:v", "-map", "1:a"});
    if (!wav.empty()) AddSlowing(args, slow);
    args.insert(args.end(), {"-c:v", "copy", "-t", std::to_string(seconds)});
    const bool isMp4 = format.ending == "mp4", hasSoundEncoder = !formats::Value(format.options, "-c:a").empty();
    if (!hasSoundEncoder) args.insert(args.end(), {"-c:a", isMp4 ? "aac" : "pcm_s16le"});
    if (isMp4 && !hasSoundEncoder && formats::Value(format.options, "-b:a").empty()) args.insert(args.end(), {"-b:a", "320k"});
    AddOptions(args, format, true);
    if (isMp4) args.insert(args.end(), {"-movflags", "+faststart"});
    args.insert(args.end(), {"-f", ContainerOf(format), out});
    return args;
}

size_t BytesPerPixel(Source source) { return source == Source::Clear ? 8 : source == Source::Gray || source == Source::FullGray ? 2 : 4; }

}
