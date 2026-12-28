#include "../src/core/take.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <set>
#include <tuple>
#include <sys/stat.h>
#include <unistd.h>

using formats::Source;
using layers::List;
using Names = std::set<std::string>;
constexpr size_t kWidth = 64, kHeight = 48;

static int g_failed = 0;
static void Expect(const std::string &name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name.c_str());
    g_failed += !ok;
}
static List Layers(std::initializer_list<const char *> lines) {
    List list;
    std::string error;
    for (const char *line : lines)
        if (!layers::Read(list, line, error)) Expect(line + (": " + error), false);
    return list;
}
static take::Settings Settings(const formats::Names &names, bool allOrNothing) {
    take::Settings settings;
    std::string error;
    settings.ffmpeg = encoder::Ffmpeg(), settings.wanted.formats = names, settings.allOrNothing = allOrNothing;
    formats::Read(settings.wanted.own, "small mp4 -c:v libx264 -crf 30", error);
    formats::Read(settings.wanted.own, "old tga -compression_level 1", error);
    return settings;
}
static std::string NewFolder() {
    char folder[] = "/tmp/take_test_XXXXXX";
    return std::string(mkdtemp(folder)) + "/";
}
static Names Files(const std::string &folder) {
    Names names;
    DIR *d = opendir(folder.c_str());
    while (dirent *e = readdir(d))
        if (e->d_name[0] != '.') names.insert(e->d_name);
    closedir(d);
    return names;
}
static std::string Probe(const std::string &file) {
    const std::string command = "ffprobe -v error -count_frames -show_entries stream=codec_name,profile,nb_read_frames -of csv=p=0 \"" + file + "\"";
    char line[256] = "";
    FILE *out = popen(command.c_str(), "r");
    if (fgets(line, sizeof line, out)) line[strcspn(line, "\n")] = 0;
    pclose(out);
    return line;
}
static size_t FrameSize(Source source) { return kWidth * kHeight * (source == Source::Clear ? 8 : source == Source::Gray || source == Source::FullGray ? 2 : 4); }
static std::string Record(take::Take &take, int frames) {
    std::string error;
    if (!take.Open(int(kWidth), int(kHeight), error)) return error;
    const auto frame = std::make_shared<std::vector<char>>(kWidth * kHeight * 8, 1);
    std::vector<encoder::Picture> pictures;
    for (const outputs::Picture &picture : take.Pictures()) pictures.push_back({{frame, frame->data()}, FrameSize(picture.source)});
    for (int f = 0; f < frames; f++)
        if (!take.WriteFrame(pictures, error)) return error;
    return "";
}
static std::string FailsToComplete(const std::string &folder) {
    const std::string path = folder + ".ffmpeg";
    std::ofstream(path) << "#!/bin/bash\ncase \"$*\" in *pipe:0*) exec \"" << encoder::Ffmpeg() << "\" \"$@\";; esac\nexit 228\n";
    chmod(path.c_str(), 0755);
    return path;
}
static std::string FullDiskFor(const std::string &folder, const std::string &file) {
    const std::string path = folder + ".ffmpeg";
    std::ofstream(path) << "#!/bin/bash\ncase \"$*\" in *pipe:0*\"" << file
                        << "\"*) head -c 40000 > /dev/null; echo 'No space left on device' >&2; exit 1;; esac\nexec \"" << encoder::Ffmpeg() << "\" \"$@\"\n";
    chmod(path.c_str(), 0755);
    return path;
}

static void SixLayers() {
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    const List six = Layers({"clean", "players", "hud name=\"my hud\" background=black", "mask", "depth", "depth name=\"50% far\" as=exr"});
    Expect("prepares and creates nothing", take.Prepare(at + "ace.mp4", six, Settings({"h264"}, false), error) && Files(at).empty());
    Expect("records", Record(take, 30).empty());
    const take::Outcome done = take.Finish("", "");
    Expect("all files are there, and nothing else",
           done.error.empty() && Files(at) == Names({"ace.mp4", "ace clean.mp4", "ace players.mov", "ace my hud.mp4", "ace mask.mp4", "ace depth.mov", "ace 50% far"}));
    Expect("they are told in their order", done.saved.size() == 7 && done.saved[0].layer.empty() && done.saved[0].path == at + "ace.mp4" &&
                                               done.saved[2].layer == "players" && done.saved[6].path == at + "ace 50% far");
    for (const auto &[name, form] : {std::pair{"ace.mp4", "h264,High,30"}, {"ace clean.mp4", "h264,High,30"}, {"ace players.mov", "prores,4444,30"},
                                     {"ace my hud.mp4", "h264,High,30"}, {"ace mask.mp4", "h264,High,30"}, {"ace depth.mov", "prores,4444,30"}}) {
        const std::string is = Probe(at + name);
        Expect(std::string(name) + " is " + is, is == form);
    }
    const Names pictures = Files(at + "ace 50% far");
    Expect("30 pictures in the folder", pictures.size() == 30 && *pictures.begin() == "000001.exr" && *pictures.rbegin() == "000030.exr");
}

static void ExistingFiles() {
    for (const auto &[layer, taken] : {std::pair{"world", "ace.mp4"}, {"players", "ace players.mov"}, {"depth name=\"50% far\" as=exr", "ace 50% far"}}) {
        const std::string at = NewFolder();
        std::ofstream(at + taken) << "mine";
        take::Take take;
        std::string error;
        const bool ok = take.Prepare(at + "ace.mp4", Layers({"clean", layer}), Settings({"h264"}, false), error);
        Expect(std::string("refuses because of ") + taken, !ok && error == at + taken + " already exists." && Files(at) == Names({taken}));
    }
    for (const auto &[one, other, same] : {std::tuple{"clean name=\"Дым\"", "world name=\"дым\"", "ace дым.mp4"}, {"players name=x", "depth name=x.mov as=exr", "ace x.mov"}}) {
        const std::string at = NewFolder();
        take::Take take;
        std::string error;
        const bool ok = take.Prepare(at + "ace.mp4", Layers({one, other}), Settings({"h264"}, false), error);
        Expect(std::string("refuses ") + one + " and " + other, !ok && error == "two files would have the same name: " + at + same + ". Give the layer or the format another name." && Files(at).empty());
    }
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    const List two = Layers({"hud", "depth as=exr"});
    take.Prepare(at + "a.mp4", two, Settings({"h264"}, true), error);
    Record(take, 5);
    std::ofstream(at + "a hud.mov") << "mine";
    const take::Outcome done = take.Finish("", "");
    Expect("a file that appeared meanwhile is not replaced",
           done.error == at + "a hud.mov was created by something else meanwhile" && done.saved.empty() && Files(at) == Names({"a hud.mov"}));
}

static void Formats() {
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    const List both = Layers({"world", "hud"});
    take.Prepare(at + "p.mov", both, Settings({"prores"}, true), error);
    Expect("a clip of a job", Record(take, 10).empty() && take.Finish("", "").error.empty() && Files(at) == Names({"p.mov", "p world.mov", "p hud.mov"}));
    Expect("ProRes layers", Probe(at + "p world.mov") == "prores,HQ,10" && Probe(at + "p hud.mov") == "prores,4444,10");
}

static void Problems() {
    const List both = Layers({"world", "hud"});
    std::string error;
    {
        const std::string at = NewFolder();
        take::Take take;
        take.Prepare(at + "a.mp4", both, Settings({"h264"}, false), error);
        Record(take, 12);
        const take::Outcome done = take.Finish("the game's resolution changed", "");
        Expect("what was recorded until a problem is kept",
               done.error == "the game's resolution changed" && done.saved.size() == 3 && Probe(at + "a hud.mov") == "prores,4444,12");
    }
    for (const bool job : {false, true}) {
        const std::string at = NewFolder();
        take::Settings settings = Settings({"h264"}, job);
        settings.ffmpeg = FullDiskFor(at, "a hud");
        take::Take take;
        take.Prepare(at + "a.mp4", both, settings, error);
        const std::string problem = Record(take, 300);
        const std::string frames = std::to_string(take.Frames());
        const take::Outcome done = take.Finish(problem, "");
        Expect("a full disk is told: " + done.error, !done.error.find("layer hud: ") && done.error.find("No space left") != std::string::npos);
        if (job) Expect("nothing of a clip stays", done.saved.empty() && Files(at).empty());
        else
            Expect("the other files are kept, equally long: " + frames, Files(at) == Names({"a.mp4", "a world.mp4"}) &&
                                                                            Probe(at + "a.mp4") == "h264,High," + frames && Probe(at + "a world.mp4") == "h264,High," + frames);
    }
    for (const bool job : {false, true}) {
        const std::string at = NewFolder();
        take::Settings settings = Settings({"h264"}, job);
        settings.ffmpeg = FailsToComplete(at);
        take::Take take;
        take.Prepare(at + "a.mp4", both, settings, error);
        Record(take, 12);
        const take::Outcome done = take.Finish("", "");
        Expect("a file that cannot be completed is told: " + done.error, done.error == "ffmpeg failed (exit code 228): No space left on device");
        if (job) Expect("nothing of this clip stays", done.saved.empty() && Files(at).empty());
        else Expect("the picture is kept", done.saved.size() == 3 && Files(at) == Names({"a.mp4", "a world.mp4", "a hud.mov"}) && Probe(at + "a.mp4") == "h264,High,12");
    }
    for (const bool layered : {false, true}) {
        const std::string at = NewFolder();
        take::Settings settings = Settings({"h264"}, false);
        settings.spare = ~0ull;
        take::Take take;
        take.Prepare(at + "a.mp4", layered ? both : List{}, settings, error);
        Expect(layered ? "ends before the disk is full" : "without layers it does not look at the disk", Record(take, 5) == (layered ? "the disk is almost full" : ""));
        take.Finish("", "");
        Expect("with the right files", Files(at) == (layered ? Names{} : Names{"a.mp4"}));
    }
    const std::string at = NewFolder();
    take::Take take;
    take.Prepare(at + "a.mp4", {}, Settings({"h264"}, false), error);
    Record(take, 5);
    Expect("without layers, a recording that failed is not kept", take.Finish("problem", "").saved.empty() && Files(at).empty());
    take.Prepare(at + "a.mp4", both, Settings({"h264"}, false), error);
    Expect("no frames", take.Finish("", "").error == "no frames were rendered" && Files(at).empty());
}

static std::string FirstOf(const std::string &folder) { return *Files(folder).begin(); }

static void SeveralFormats() {
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    const List three = Layers({"players format=prores4444,png", "depth format=lossless,old", "world"});
    Expect("prepares nine files" + error, take.Prepare(at + "ace.mov", three, Settings({"prores", "small", "png", "lossless"}, true), error) && take.Files() == 9);
    Expect("tries them all" + error, take.Try(int(kWidth), int(kHeight), error) && Files(at).empty());
    Expect("records", Record(take, 25).empty());
    const take::Outcome done = take.Finish("", "");
    Expect("all files are there: " + done.error,
           done.error.empty() && Files(at) == Names({"ace.mov", "ace small.mp4", "ace png", "ace lossless.mkv", "ace players.mov", "ace players png", "ace depth.mkv", "ace depth old", "ace world.mov"}));
    for (const auto &[name, form] : {std::pair{"ace.mov", "prores,HQ,25"}, {"ace small.mp4", "h264,High,25"}, {"ace lossless.mkv", "ffv1,unknown,25"}, {"ace players.mov", "prores,4444,25"},
                                     {"ace depth.mkv", "ffv1,unknown,25"}, {"ace world.mov", "prores,HQ,25"}}) {
        const std::string is = Probe(at + name);
        Expect(std::string(name) + " is " + is, is == form);
    }
    for (const auto &[folder, first] : {std::pair{"ace png", "000001.png"}, {"ace players png", "000001.png"}, {"ace depth old", "000001.tga"}})
        Expect(std::string("25 pictures in ") + folder, Files(at + folder).size() == 25 && FirstOf(at + folder) == first);
    take::Remove(done.saved);
    Expect("all of them can be removed again", done.saved.size() == 9 && Files(at).empty());
}

static void Pictures() {
    for (const auto &[file, folder] : {std::pair{"ace", "ace"}, {"ace.png", "ace"}, {"v1.2", "v1.2"}}) {
        const std::string at = NewFolder();
        take::Take take;
        std::string error, video;
        const take::Settings settings = Settings({"png", "small"}, false);
        outputs::Name(at + file, settings.wanted, video, error);
        take.Prepare(video, {}, settings, error);
        Record(take, 5);
        const take::Outcome done = take.Finish("", "");
        Expect(std::string(file) + " as pictures", done.error.empty() && Files(at) == Names({folder, std::string(folder) + " small.mp4"}) && Files(at + folder).size() == 5);
        Expect("a folder that is there already is not touched", !take.Prepare(video, {}, settings, error) && error == at + folder + " already exists." && Files(at + folder).size() == 5);
    }
    for (const auto &[names, file, video] : {std::tuple{"h264", "a", "a.mp4"}, {"h264", "a.MP4", "a.MP4"}, {"prores", "a.b", "a.b.mov"}, {"lossless", "a.mkv", "a.mkv"}, {"png", "a.png", "a"},
                                             {"prores", "a.mp4", ""}, {"png", "a.mov", ""}, {"h264", "a.mkv", ""}, {"nothere", "a", ""}}) {
        outputs::Wanted wanted;
        wanted.formats = {names};
        std::string is, error;
        const bool ok = outputs::Name(file, wanted, is, error);
        Expect(std::string(file) + " with " + names + (ok ? " is " + is : ": " + error), ok ? is == video : !*video && !error.empty());
    }
}

static void Refusals() {
    for (const auto &[lines, names, problem] : {std::tuple{"players format=h264", "h264", "the format h264 has no transparency"}, {"hud format=png,small", "h264", "the format small has no transparency"},
                                                {"world format=nothere", "h264", "unknown format 'nothere'"}, {"world", "nothere", "unknown format 'nothere'"}, {"world name=small", "h264,small", "two files would have the same name"}}) {
        const std::string at = NewFolder();
        take::Take take;
        std::string error;
        formats::Names wanted;
        formats::ReadNames(names, wanted, error);
        const bool ok = take.Prepare(at + "a.mp4", Layers({lines}), Settings(wanted, false), error);
        Expect(std::string("refuses ") + lines + " with " + names + ": " + error, !ok && !error.find(problem) && Files(at).empty());
    }
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    const formats::Names four = {"h264", "small", "png", "prores"};
    const List much = Layers({"world format=h264,small,png,prores", "clean format=h264,small,png,prores", "mask"});
    Expect("refuses 13 files: ", !take.Prepare(at + "a.mp4", much, Settings(four, false), error) && error == "a recording can have at most 12 files, but these are 13.");
    Expect("a layer with a background takes h264", take.Prepare(at + "a.mp4", Layers({"players background=green format=h264"}), Settings({"h264"}, false), error));
}

static void Tries() {
    for (const auto &[line, told] : {std::pair{"bad mp4 -c:v libx264 -crf abc", "the format bad does not work: Undefined constant"}, {"bad mp4 -c:v libx264 -preset quick", "the format bad does not work: x264 [error]: invalid preset 'quick'"},
                                     {"bad mov -c:v dnxhd -profile:v dnxhd", "the format bad does not work: "}, {"bad mp4 -c:v utvideo", "the format bad does not work: "}, {"bad mp4 -c:v libx264 -c:a pcm_s16le -tag:v zzzz", "the format bad does not work: "}}) {
        const std::string at = NewFolder();
        take::Take take;
        std::string error;
        take::Settings settings = Settings({"h264", "bad"}, false);
        formats::Read(settings.wanted.own, line, error);
        take.Prepare(at + "a.mp4", {}, settings, error);
        const bool ok = take.Try(int(kWidth), int(kHeight), error);
        Expect(std::string("tries ") + line + ": " + error, !ok && !error.find(told) && Files(at).empty());
    }
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    take::Settings settings = Settings({"h264"}, false);
    settings.ffmpeg = at + ".old";
    std::ofstream(settings.ffmpeg) << "#!/bin/bash\ncat > /dev/null\necho \"[vost#0:0 @ 0x1] Unknown encoder 'libx264'\" >&2\nexit 8\n";
    chmod(settings.ffmpeg.c_str(), 0755);
    take.Prepare(at + "a.mp4", {}, settings, error);
    Expect("an encoder that ffmpeg does not have", !take.Try(int(kWidth), int(kHeight), error) && error == "the format h264 does not work: Unknown encoder 'libx264'");
    settings = Settings({"h264"}, false), error.clear();
    formats::Read(settings.wanted.own, "tall mp4 -c:v libx264 -level 3.0 -pix_fmt yuv420p", error);
    settings.wanted.formats = {"hevc"};
    take.Prepare(at + "a.mp4", {}, settings, error);
    Expect("a size that the encoder refuses: " + error, !take.Try(20000, 20000, error) && !error.find("the format hevc does not work: ") && Files(at).empty());
}

static std::string Silence(const std::string &at) {
    const std::string wav = at + ".wav-of-the-game";
    if (system(("\"" + encoder::Ffmpeg() + "\" -v error -f lavfi -i sine=440:r=44100:d=0.5 -ac 2 -f wav \"" + wav + "\"").c_str())) return "";
    return wav;
}
static bool HasSound(const std::string &file) { return !system(("ffprobe -v error -show_entries stream=codec_type -of csv=p=0 \"" + file + "\" | grep -q audio").c_str()); }

static void SoundFiles() {
    for (const auto &[names, name, files, inVideo] : {std::tuple{formats::Names{"h264"}, "video", Names{"a.mp4"}, true}, {formats::Names{"h264"}, "file", Names{"a.mp4", "a.wav"}, false},
                                                      {formats::Names{"h264"}, "both", Names{"a.mp4", "a.wav"}, true}, {formats::Names{"h264"}, "off", Names{"a.mp4"}, false},
                                                      {formats::Names{"png"}, "video", Names{"a", "a.wav"}, false}, {formats::Names{"png", "small"}, "video", Names{"a", "a small.mp4"}, false},
                                                      {formats::Names{"png"}, "off", Names{"a"}, false}}) {
        const std::string at = NewFolder(), wav = Silence(at);
        take::Settings settings = Settings(names, true);
        take::Take take;
        std::string error, video;
        const bool known = outputs::ReadSound(name, settings.sound);
        settings.slow = 2;
        outputs::Name(at + "a", settings.wanted, video, error);
        take.Prepare(video, {}, settings, error);
        Record(take, 60);
        const take::Outcome done = take.Finish("", wav);
        Expect(names[0] + " with sound " + name + ": " + done.error, known && done.error.empty() && Files(at) == files && done.saved.size() == files.size());
        if (names[0] == "h264") Expect(inVideo ? "the video has sound" : "the video has no sound", HasSound(at + "a.mp4") == inVideo);
        if (files.count("a small.mp4")) Expect("the other format has the sound", HasSound(at + "a small.mp4"));
        if (files.count("a.wav")) {
            const std::string length = Probe(at + "a.wav");
            Expect("the file is a WAV: " + length, !length.find("pcm_s16le") && done.saved.back().extra == "sound");
            Expect("and is not replaced", !take.Prepare(video, {}, settings, error) && error.find("already exists") != std::string::npos);
        }
    }
    for (const bool allOrNothing : {false, true}) {
        const std::string at = NewFolder();
        take::Settings settings = Settings({"h264"}, allOrNothing);
        settings.sound = outputs::Sound::File;
        take::Take take;
        std::string error;
        take.Prepare(at + "a.mp4", {}, settings, error);
        Record(take, 10);
        const take::Outcome done = take.Finish("", at + "missing");
        Expect(std::string(allOrNothing ? "a job without its sound keeps nothing: " : "a video stays when its sound cannot be saved: ") + done.error,
               !done.error.find("sound: ") && Files(at) == (allOrNothing ? Names{} : Names{"a.mp4"}) && done.saved.size() == (allOrNothing ? 0 : 1));
    }
    outputs::Sound sound;
    Expect("unknown choice", !outputs::ReadSound("loud", sound));
}

static void Takes() {
    const std::string at = NewFolder();
    std::string error, video = at + "ace {take}.mov";
    const List hud = Layers({"hud"});
    std::ofstream(at + "ace 1.mov") << "mine";
    std::ofstream(at + "ace 2 hud.mov") << "mine";
    std::ofstream(at + "ace 4.mov") << "mine";
    Expect("the smallest free number", take::Take::FindTake(video, hud, Settings({"prores"}, false), error) && video == at + "ace 3.mov");
    video = at + "ace.mov";
    Expect("a name without {take} stays", take::Take::FindTake(video, hud, Settings({"prores"}, false), error) && video == at + "ace.mov");
}

static void OneOfSeveralFails() {
    for (const bool job : {false, true}) {
        const std::string at = NewFolder();
        take::Settings settings = Settings({"h264", "small", "png"}, job);
        settings.ffmpeg = FullDiskFor(at, "a small");
        take::Take take;
        std::string error;
        take.Prepare(at + "a.mp4", {}, settings, error);
        const std::string problem = Record(take, 300);
        const std::string frames = std::to_string(take.Frames());
        const take::Outcome done = take.Finish(problem, "");
        Expect("a format that stops is told: " + done.error, !done.error.find("format small: "));
        if (job) Expect("nothing of a clip stays", done.saved.empty() && Files(at).empty());
        else Expect("the other files are kept, equally long: " + frames, Files(at) == Names({"a.mp4", "a png"}) && Probe(at + "a.mp4") == "h264,High," + frames && std::to_string(Files(at + "a png").size()) == frames);
    }
}

int main() {
    SeveralFormats();
    Pictures();
    Refusals();
    Tries();
    SoundFiles();
    Takes();
    OneOfSeveralFails();
    SixLayers();
    ExistingFiles();
    Formats();
    Problems();
    return g_failed != 0;
}
