#include "recorder.h"
#include "background.h"
#include "console.h"
#include "encoder.h"
#include "engine.h"
#include "layereffects.h"
#include "layering.h"
#include "layerpictures.h"
#include "opengl.h"
#include "passes.h"
#include "soundtrack.h"
#include "sum.h"
#include "take.h"
#include "text.h"
#include "variables.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <memory>
#include <mutex>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

constexpr int kMostFps = 2000, kMostFramesWithoutLayers = 30;

enum class State { Idle, Arming, Ready, Starting, Recording, Failed, Finishing };
std::atomic<State> g_state{State::Idle};

std::mutex g_mutex;
take::Take g_take;
layers::List g_layers;
int g_framesWithoutLayers = 0;
int g_width = 0, g_height = 0;
int g_fps = 60, g_gameFps = 60;
std::atomic<unsigned long long> g_frames{0};
int g_armingTicks = 0;
bool g_hold = false, g_playDemo = false;
std::atomic<int> g_demoTick{0};
recorder::Result g_last;
std::vector<long> g_soundAtFrame;
long g_soundBegan = 0;
std::string g_error, g_wav, g_sound, g_oldFramerate;
looks::Variables g_variables, g_usualVariables;
shutter::Blur g_nextBlur, g_blur;
formats::List g_formats;
outputs::Sound g_nextSound = outputs::Sound::Video;
std::atomic<int> g_windowWidth{0}, g_windowHeight{0};
shutter::Part g_part;
std::atomic<bool> g_isPictureBegun{false}, g_endsAfterPicture{false};
std::atomic<double> g_step{0};
std::unique_ptr<sum::Sum> &g_sum = *new std::unique_ptr<sum::Sum>;

void MeasureWindow(void *window, int &width, int &height) {
    using SizeFn = void (*)(void *, int *, int *);
    static const auto drawableSize = reinterpret_cast<SizeFn>(dlsym(RTLD_DEFAULT, "SDL_GL_GetDrawableSize"));
    if (drawableSize) drawableSize(window, &width, &height);
}

encoder::Picture ReadPicture(GLuint framebuffer) {
    const auto pixels = std::make_shared<std::vector<char>>(size_t(g_width) * g_height * 4);
    GLint fbo = 0, packBuffer = 0, readBuffer = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &fbo);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, framebuffer);
    glGetIntegerv(GL_READ_BUFFER, &readBuffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glReadBuffer(framebuffer ? GL_COLOR_ATTACHMENT0_EXT : GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glReadPixels(0, 0, g_width, g_height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, pixels->data());
    glReadBuffer(readBuffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, fbo);
    glPopClientAttrib();
    return {{pixels, pixels->data()}, pixels->size()};
}

void NextStep() {
    g_step = shutter::StepAfter(g_blur, g_gameFps, g_part.sample);
    if (!g_blur.IsOff()) engine::OverrideCvar("host_framerate", 1 / g_step);
    g_part = g_part.Next();
    g_isPictureBegun = g_part.sample > 0;
    passes::TakePart(g_part);
}

void RemoveSound() {
    for (auto *p : {&g_wav, &g_sound})
        if (!p->empty()) unlink(p->c_str());
}

std::string What(const take::File &file) {
    if (!file.layer.empty()) return "and the layer";
    if (!file.extra.empty()) return "and the " + file.extra;
    return g_last.ok ? "and" : "saved until then:";
}

void Finish() {
    const bool sound = g_take.Frames() && soundtrack::SampleCount(g_wav) > 0;
    std::string error;
    if (sound && !soundtrack::Align(g_wav, g_soundAtFrame, g_gameFps, g_sound, error) && g_error.empty()) g_error = error;
    const take::Outcome outcome = g_take.Finish(g_error, sound && error.empty() ? g_sound : "");
    RemoveSound();
    g_last.ok = outcome.error.empty();
    g_last.error = outcome.error;
    g_last.file = g_take.Video();
    g_last.seconds = g_take.Seconds();
    g_last.frames = g_take.Frames();
    g_last.width = g_width;
    g_last.height = g_height;
    g_last.saved = outcome.saved;
    if (g_last.ok) console::Print("afx_record: saved %s (%llu frames, %.3f s, %dx%d, %d fps%s)\n", g_last.file.c_str(), g_last.frames, g_last.seconds,
                                  g_width, g_height, g_fps, sound ? "" : ", no sound: the demo was paused");
    else console::Print("afx_record: recording failed: %s\n", outcome.error.c_str());
    for (const take::File &file : outcome.saved)
        if (file.path != g_last.file || !g_last.ok) console::Print("afx_record: %s %s\n", What(file).c_str(), file.path.c_str());
    g_state = State::Idle;
}

void GiveBack() {
    passes::TakePart({});
    engine::Exec("host_framerate " + g_oldFramerate);
    engine::AllowSlowFrames(false);
    background::Keep(background::kRecording, false);
    variables::Change(std::exchange(g_usualVariables, {}));
}

void EndEngineRecording() {
    g_endsAfterPicture = false;
    g_state = State::Finishing;
    { std::lock_guard<std::mutex> wait(g_mutex); }
    engine::Exec("endmovie");
    GiveBack();
    engine::Exec("afx_record _finish");
}

constexpr const char *kWrongCrf = "crf must be a whole number from 1 (best) to 51 (smallest file).";
constexpr const char *kUsage = "Usage: afx_record start <file> [fps] [formats] [slow] [crf]\n       afx_record stop\n"
                               "       afx_record format list\n       afx_record format add <name> <ending> \"<options>\"\n"
                               "       afx_record format edit <name> [+] \"<options>\"\n       afx_record format remove <name>\n"
                               "       afx_record blur <samples> [shutter=<degrees>] [trail=<percent>]|off\n       afx_record blur\n"
                               "       afx_record sound video|file|both|off\n       afx_record sound\n"
                               "       afx_record set\n       afx_record set <variable> <value>|default\n       afx_record set default";

std::string Start(const std::vector<std::string> &words) {
    if (words.empty() || words.size() > 5) return kUsage;
    std::string error;
    recorder::Settings settings;
    if (words.size() > 1) settings.fps = atoi(words[1].c_str());
    if (words.size() > 2 && !formats::ReadNames(words[2], settings.files.formats, error)) return error + ".";
    if (words.size() > 3) settings.slow = atoi(words[3].c_str());
    if (settings.slow < 1 || settings.slow > 10) return "slow must be a whole number from 1 to 10.";
    if (words.size() > 4 && !(settings.files.crf = atoi(words[4].c_str()))) return kWrongCrf;
    settings.blur = g_nextBlur, settings.sound = g_nextSound;
    recorder::Begin(recorder::ResolvePath(words[0]), settings, false, error);
    return error;
}

std::string BlurCommand(const std::vector<std::string> &words) {
    if (words.empty()) {
        if (g_nextBlur.IsOff()) console::Print("Motion blur is off.\n");
        else console::Print("Motion blur: %d samples, shutter %s degrees, trail %s percent.\n", g_nextBlur.samples, looks::WriteNumber(g_nextBlur.degrees).c_str(), looks::WriteNumber(g_nextBlur.trail).c_str());
        return "";
    }
    if (words[0] == "off") return words.size() == 1 ? recorder::SetBlur({}) : kUsage;
    shutter::Blur blur;
    std::string error;
    double samples = 0;
    if (!text::ReadNumber(words[0], samples) || samples != int(samples)) return kUsage;
    blur.samples = int(samples);
    for (size_t i = 1; i < words.size(); i++) {
        const size_t equals = words[i].find('=');
        const std::string name = words[i].substr(0, equals);
        double *into = name == "shutter" ? &blur.degrees : name == "trail" ? &blur.trail : nullptr;
        if (!into || equals == std::string::npos || !text::ReadNumber(words[i].substr(equals + 1), *into)) return kUsage;
    }
    return shutter::Check(blur, error) ? recorder::SetBlur(blur) : error + ".";
}

std::string SoundCommand(const std::vector<std::string> &words) {
    static const char *const kMeanings[] = {"is in the video", "is saved as a WAV file next to the video", "is in the video and in a WAV file next to it", "is not saved"};
    if (words.empty()) return console::Print("The sound %s.\n", kMeanings[int(g_nextSound)]), "";
    outputs::Sound sound;
    return words.size() == 1 && outputs::ReadSound(words[0], sound) ? recorder::SetSound(sound) : kUsage;
}

std::string FormatCommand(const std::vector<std::string> &words) {
    if (words.empty() || (words.size() == 1 && words[0] == "list")) {
        for (const formats::Format &format : formats::BuiltIn()) console::Print("  %s, built in: %s \"%s\"\n", format.name.c_str(), format.ending.c_str(), formats::Write(format.options).c_str());
        for (const formats::Format &format : g_formats) console::Print("  %s: %s \"%s\"\n", format.name.c_str(), format.ending.c_str(), formats::Write(format.options).c_str());
        return "";
    }
    formats::List changed = g_formats;
    std::string error;
    if (!formats::Edit(changed, words, error)) return error.empty() ? kUsage : error + ".";
    return recorder::SetFormats(changed);
}

std::string SettingCommand(const std::vector<std::string> &words) {
    const std::string name = words.empty() ? "" : words[0];
    std::string error;
    if (words.empty()) {
        if (g_variables.empty()) console::Print("Recordings use the variables of the game as they are.\n");
        for (const auto &[variable, value] : g_variables) console::Print("  %s %s\n", variable.c_str(), looks::WriteNumber(value).c_str());
        return "";
    }
    if (words.size() > 2) return kUsage;
    if (words.size() == 1) return name == "default" ? recorder::SetVariables({}) : kUsage;
    looks::Variables changed = g_variables;
    if (words[1] == "default")
        changed.erase(std::remove_if(changed.begin(), changed.end(), [&](const auto &variable) { return variable.first == name; }), changed.end());
    else if (!looks::ReadVariable(name, words[1], changed, error)) return error + ".";
    return recorder::SetVariables(changed);
}

}

namespace recorder {

const looks::Variables &VariablesNow() { return g_variables; }

std::string SetVariables(const looks::Variables &variables) {
    std::string error;
    if (g_state != State::Idle) return "wait until the recording is done.";
    if (!variables::Exist(variables, error)) return error + ".";
    g_variables = variables;
    return "";
}

const shutter::Blur &BlurNow() { return g_nextBlur; }

std::string SetBlur(const shutter::Blur &blur) {
    if (g_state != State::Idle) return "wait until the recording is done.";
    g_nextBlur = blur;
    return "";
}

outputs::Sound SoundNow() { return g_nextSound; }

std::string SetSound(outputs::Sound sound) {
    if (g_state != State::Idle) return "wait until the recording is done.";
    g_nextSound = sound;
    return "";
}

const formats::List &FormatsNow() { return g_formats; }

std::string SetFormats(const formats::List &formats) {
    if (g_state != State::Idle) return "wait until the recording is done.";
    for (const layers::Layer &layer : layering::Now()) {
        std::string error;
        for (const std::string &name : layer.formats)
            if (!formats::Find(formats, name)) return "the layer " + layer.name + " uses the format " + name + ". Give the layer another format first.";
        if (!outputs::Fits(layer, formats, error)) return error + ".";
    }
    g_formats = formats;
    return "";
}

std::string ResolvePath(std::string p) {
    const char *home = getenv("HOME");
    if (p.rfind("~/", 0) == 0 && home) return home + p.substr(1);
    if (!p.empty() && p[0] == '/') return p;
    const char *dir = getenv("AFX_OUTPUT_DIR");
    return (dir ? std::string(dir) : std::string(home ? home : "") + "/Movies") + "/" + p;
}

bool Begin(const std::string &file, const Settings &settings, bool hold, std::string &error) {
    const auto &[fps, slow, chosen, blur, sound] = settings;
    outputs::Wanted wanted = chosen;
    wanted.own = g_formats;
    auto fail = [&](const std::string &why) { return error = why, false; };
    if (g_state != State::Idle) return fail("already recording.");
    if (fps < 1 || fps > kMostFps) return fail("fps must be between 1 and 2000.");
    if (slow < 1 || fps * slow > kMostFps) return fail("fps times slow must be at most 2000.");
    if (!shutter::Fits(blur, fps * slow, error)) return error += ".", false;
    if (wanted.crf < 0 || wanted.crf > 51) return fail(kWrongCrf);
    std::string out;
    if (!outputs::Name(file, wanted, out, error)) return error += ".", false;
    if (wanted.crf && std::find(wanted.formats.begin(), wanted.formats.end(), "h264") == wanted.formats.end())
        return fail("crf is only for h264. " + wanted.formats[0] + " always has the same quality.");
    std::string dir = out.substr(0, out.rfind('/'));
    if (access(dir.c_str(), W_OK)) return fail("cannot write to folder " + dir + ".");
    std::string ffmpeg = encoder::Ffmpeg();
    if (ffmpeg.empty())
        return fail("ffmpeg not found. Install it (brew install ffmpeg) or set AFX_FFMPEG to its path before "
                    "starting the game.");
    if (!engine::GetCvar("host_framerate", g_oldFramerate))
        return fail("cannot read host_framerate; unsupported game version?");
    char cwd[4096];
    if (!getcwd(cwd, sizeof cwd)) return fail("getcwd failed.");
    const layers::List recorded = layers::Recorded(layering::Now());
    take::Settings files;
    files.ffmpeg = ffmpeg, files.fps = fps, files.slow = slow, files.allOrNothing = hold;
    files.wanted = wanted, files.sound = sound;
    if (!hold && !take::Take::FindTake(out, recorded, files, error)) return false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_take.Prepare(out, recorded, files, error)) return false;
        if (g_windowWidth > 0 && !g_take.Try(g_windowWidth, g_windowHeight, error)) return error += ".", false;
        g_layers = recorded;
        g_framesWithoutLayers = 0;
        g_sound = out + ".part-sound";
        g_wav = std::string(cwd) + "/csgo/afx_rec_" + std::to_string(getpid()) + ".WAV";
        g_fps = fps;
        g_gameFps = fps * slow;
        g_blur = blur;
        g_part = shutter::FirstPart(blur);
        g_isPictureBegun = g_endsAfterPicture = false;
        g_step = 1.0 / g_gameFps;
        g_soundAtFrame.clear();
        g_armingTicks = 0;
        g_hold = hold;
        g_playDemo = false;
        g_last = Result();
        g_error.clear();
        RemoveSound();
    }
    engine::Exec("host_framerate " + std::to_string(fps * slow));
    if (!engine::AllowSlowFrames(true))
        console::Print("afx_record: if this computer is busy, the movement in the video may be jerky.\n");
    if (!background::Keep(background::kRecording, true))
        console::Print("afx_record: keep the game window in front, or the recording will have no sound.\n");
    g_usualVariables = variables::Change(g_variables);
    g_state = State::Arming;
    for (const layers::Layer &layer : recorded) layereffects::PrintProblems(layer);
    console::Print("afx_record: recording to %s\n", out.c_str());
    return true;
}

bool Ready() { return g_state == State::Ready; }
bool IsIdle() { return g_state == State::Idle; }
const Result &Last() { return g_last; }
bool IsRecording() { return g_state == State::Recording; }
bool IsStarted() { return g_state == State::Starting || g_state == State::Recording; }
const layers::List &Layers() {
    static const layers::List none;
    return IsIdle() ? none : g_layers;
}
bool IsBlurred() { return !IsIdle() && !g_blur.IsOff(); }
double Seconds() { return g_frames / double(g_fps); }
unsigned long long Pictures() { return g_frames; }
double PictureSeconds() { return 1.0 / g_fps; }
void PlayDemoAtStart() { g_playDemo = true; }
void SetDemoTick(int tick) { g_demoTick = tick; }
double FrameSeconds() { return g_state == State::Idle ? 0 : g_step.load(); }

void Trigger() {
    if (g_state != State::Ready) return;
    g_state = State::Starting;
    g_frames = 0;
    if (!g_blur.IsOff()) passes::TakePart(g_part);
    g_take.Announce({g_wav, g_sound});
    engine::Exec("startmovie afx_rec_" + std::to_string(getpid()) + " wav");
    engine::Exec("afx_record _begin");
}

void Stop() {
    if (g_state != State::Recording) return;
    if (g_isPictureBegun) g_endsAfterPicture = true;
    else EndEngineRecording();
}

void Cancel() {
    if (g_state != State::Arming && g_state != State::Ready) return;
    GiveBack();
    g_state = State::Idle;
}

std::string Command(const sdk::CCommand &args) {
    const std::string verb = args.Arg(1);
    const std::vector<std::string> words = text::Words(text::After(args.AllArgs(), 1));
    if (verb == "start") return Start(words);
    if (verb == "blur") return BlurCommand(words);
    if (verb == "sound") return SoundCommand(words);
    if (verb == "format") return FormatCommand(words);
    if (verb == "set") return SettingCommand(words);
    if (verb == "_begin") {
        if (g_state == State::Starting) {
            g_state = State::Recording;
            if (g_playDemo) engine::Exec("demo_resume");
        }
        return "";
    }
    if (verb == "_finish") {
        if (g_state == State::Finishing) Finish();
        return "";
    }
    if (verb == "stop") {
        if (g_state == State::Arming || g_state == State::Starting) return "still starting, try again.";
        if (g_state != State::Recording) return "not recording.";
        Stop();
        return "";
    }
    return kUsage;
}

void OnTick() {
    if (g_state == State::Failed || (g_state == State::Recording && g_endsAfterPicture && !g_isPictureBegun)) EndEngineRecording();
    if (g_state == State::Arming && ++g_armingTicks == kPrepareFrames) {
        g_state = State::Ready;
        if (!g_hold) Trigger();
    }
}

void OnFrame(void *window) {
    if (IsIdle()) g_sum.reset();
    int w = 0, h = 0;
    MeasureWindow(window, w, h);
    g_windowWidth = w, g_windowHeight = h;
    if (g_state != State::Recording) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_state != State::Recording || (g_endsAfterPicture && !g_isPictureBegun)) return;

    const layers::Plan plan = g_layers.empty() ? layers::Plan{} : layers::MakePlan(g_layers, !g_blur.IsOff());
    const bool hasLayers = !g_layers.empty() && passes::HasDrawn(plan);
    const passes::Frame *drawn = hasLayers && g_part.IsLast() ? passes::Latest(plan) : nullptr;
    if (!g_layers.empty() && !(g_part.IsLast() ? drawn != nullptr : hasLayers)) {
        if (!g_take.IsOpen() && ++g_framesWithoutLayers < kMostFramesWithoutLayers) return;
        if (g_endsAfterPicture) return void(g_isPictureBegun = false);
        g_error = "the game did not draw the layers";
    } else if (!g_take.IsOpen()) {
        g_width = w;
        g_height = h;
        if (w <= 0 || h <= 0) g_error = "unknown window size";
        else if (drawn && (drawn->width != w || drawn->height != h)) g_error = "the game draws in another size than the window has";
        else {
            g_take.Open(w, h, g_error);
        }
    } else if (w != g_width || h != g_height || (drawn && (drawn->width != w || drawn->height != h))) {
        g_error = "the game's resolution changed";
    }
    if (g_error.empty() && !g_part.IsWhole()) {
        if (!g_part.sample) g_soundBegan = std::max(0L, soundtrack::SampleCount(g_wav));
        if (!g_sum) g_sum = std::make_unique<sum::Sum>();
        if (!g_sum->Add(0, w, h, g_part)) g_error = "the graphics card cannot add up pictures of this size";
    }
    if (g_error.empty() && g_part.IsLast()) {
        std::vector<encoder::Picture> pictures;
        for (const outputs::Picture &picture : g_take.Pictures())
            pictures.push_back(picture.layer == outputs::kUsual ? ReadPicture(g_part.IsWhole() ? 0 : g_sum->Picture())
                                                                : layerpictures::ForFile(g_layers[picture.layer - 1], picture.source, *drawn));
        if (g_take.WriteFrame(pictures, g_error)) {
            if (!g_frames++) g_last.firstTick = g_demoTick;
            g_last.lastTick = g_demoTick;
            g_soundAtFrame.push_back(g_part.IsWhole() ? std::max(0L, soundtrack::SampleCount(g_wav)) : g_soundBegan);
        }
    }
    if (!g_error.empty()) g_state = State::Failed;
    else NextStep();
}

void OnExit() {
    State s = g_state.exchange(State::Finishing);
    if (s == State::Idle || s == State::Arming || s == State::Ready) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_hold && g_error.empty()) g_error = "the game was closed";
    Finish();
}

}
