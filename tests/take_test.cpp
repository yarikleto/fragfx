// Records a video and its layers with ffmpeg, but without the game. Every check has a new folder in /tmp.
#include "../src/core/layerpictures.h"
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

using encoder::Preset;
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
static take::Settings Settings(Preset preset, bool allOrNothing) {
    take::Settings settings;
    settings.ffmpeg = encoder::Ffmpeg(), settings.preset = preset, settings.allOrNothing = allOrNothing;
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
static size_t FrameSize(Preset preset) {
    return kWidth * kHeight * (preset == Preset::Transparent ? 8 : preset == Preset::Gray ? 2 : 4);
}
// Returns why it ended early.
static std::string Record(take::Take &take, size_t tracks, int frames) {
    std::string error;
    if (!take.Open(int(kWidth), int(kHeight), error)) return error;
    const auto frame = std::make_shared<std::vector<char>>(kWidth * kHeight * 8, 1);
    std::vector<encoder::Picture> pictures;
    for (size_t t = 0; t < tracks; t++) pictures.push_back({{frame, frame->data()}, FrameSize(take.PresetOf(t))});
    for (int f = 0; f < frames; f++)
        if (!take.WriteFrame(pictures, error)) return error;
    return "";
}
// Works like ffmpeg, but fails when it completes a file.
static std::string FailsToComplete(const std::string &folder) {
    const std::string path = folder + ".ffmpeg";
    std::ofstream(path) << "#!/bin/bash\ncase \"$*\" in *pipe:0*) exec \"" << encoder::Ffmpeg() << "\" \"$@\";; esac\nexit 228\n";
    chmod(path.c_str(), 0755);
    return path;
}
// Works like ffmpeg, but the disk is full for one of the files.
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
    Expect("prepares and creates nothing", take.Prepare(at + "ace.mp4", six, Settings(Preset::H264, false), error) && Files(at).empty());
    Expect("records", Record(take, 7, 30).empty());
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
        const bool ok = take.Prepare(at + "ace.mp4", Layers({"clean", layer}), Settings(Preset::H264, false), error);
        Expect(std::string("refuses because of ") + taken, !ok && error == at + taken + " already exists." && Files(at) == Names({taken}));
    }
    for (const auto &[one, other, same] : {std::tuple{"clean name=\"Дым\"", "world name=\"дым\"", "ace дым.mp4"}, {"players name=x", "depth name=x.mov as=exr", "ace x.mov"}}) {
        const std::string at = NewFolder();
        take::Take take;
        std::string error;
        const bool ok = take.Prepare(at + "ace.mp4", Layers({one, other}), Settings(Preset::H264, false), error);
        Expect(std::string("refuses ") + one + " and " + other, !ok && error == "two layers would have the same file: " + at + same + ". Give one of them another name." && Files(at).empty());
    }
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    take.Prepare(at + "a.mp4", Layers({"hud", "depth as=exr"}), Settings(Preset::H264, true), error);
    Record(take, 3, 5);
    std::ofstream(at + "a hud.mov") << "mine";
    const take::Outcome done = take.Finish("", "");
    Expect("a file that appeared meanwhile is not replaced",
           done.error == at + "a hud.mov was created by something else meanwhile" && done.saved.empty() && Files(at) == Names({"a hud.mov"}));
}

static void Formats() {
    const std::string at = NewFolder();
    take::Take take;
    std::string error;
    take.Prepare(at + "p.mov", Layers({"world", "hud"}), Settings(Preset::ProRes, true), error);
    Expect("a clip of a job", Record(take, 3, 10).empty() && take.Finish("", "").error.empty() && Files(at) == Names({"p.mov", "p world.mov", "p hud.mov"}));
    Expect("ProRes layers", Probe(at + "p world.mov") == "prores,HQ,10" && Probe(at + "p hud.mov") == "prores,4444,10");
}

static void Problems() {
    const List both = Layers({"world", "hud"});
    std::string error;
    {
        const std::string at = NewFolder();
        take::Take take;
        take.Prepare(at + "a.mp4", both, Settings(Preset::H264, false), error);
        Record(take, 3, 12);
        const take::Outcome done = take.Finish("the game's resolution changed", "");
        Expect("what was recorded until a problem is kept",
               done.error == "the game's resolution changed" && done.saved.size() == 3 && Probe(at + "a hud.mov") == "prores,4444,12");
    }
    for (const bool job : {false, true}) {
        const std::string at = NewFolder();
        take::Settings settings = Settings(Preset::H264, job);
        settings.ffmpeg = FullDiskFor(at, "a hud");
        take::Take take;
        take.Prepare(at + "a.mp4", both, settings, error);
        const std::string problem = Record(take, 3, 300);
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
        take::Settings settings = Settings(Preset::H264, job);
        settings.ffmpeg = FailsToComplete(at);
        take::Take take;
        take.Prepare(at + "a.mp4", both, settings, error);
        Record(take, 3, 12);
        const take::Outcome done = take.Finish("", "");
        Expect("a file that cannot be completed is told: " + done.error, done.error == "ffmpeg failed (exit code 228): No space left on device");
        if (job) Expect("nothing of this clip stays", done.saved.empty() && Files(at).empty());
        else Expect("the picture is kept", done.saved.size() == 3 && Files(at) == Names({"a.mp4", "a world.mp4", "a hud.mov"}) && Probe(at + "a.mp4") == "h264,High,12");
    }
    for (const bool layered : {false, true}) {
        const std::string at = NewFolder();
        take::Settings settings = Settings(Preset::H264, false);
        settings.spare = ~0ull;
        take::Take take;
        take.Prepare(at + "a.mp4", layered ? both : List{}, settings, error);
        Expect(layered ? "ends before the disk is full" : "without layers it does not look at the disk", Record(take, layered ? 3 : 1, 5) == (layered ? "the disk is almost full" : ""));
        take.Finish("", "");
        Expect("with the right files", Files(at) == (layered ? Names{} : Names{"a.mp4"}));
    }
    const std::string at = NewFolder();
    take::Take take;
    take.Prepare(at + "a.mp4", {}, Settings(Preset::H264, false), error);
    Record(take, 1, 5);
    Expect("without layers, a recording that failed is not kept", take.Finish("problem", "").saved.empty() && Files(at).empty());
    take.Prepare(at + "a.mp4", both, Settings(Preset::H264, false), error);
    Expect("no frames", take.Finish("", "").error == "no frames were rendered" && Files(at).empty());
}

int main() {
    SixLayers();
    ExistingFiles();
    Formats();
    Problems();
    return g_failed != 0;
}
