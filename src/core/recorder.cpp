#include "recorder.h"
#include "background.h"
#include "console.h"
#include "encoder.h"
#include "engine.h"
#include "layering.h"
#include "layerpictures.h"
#include "opengl.h"
#include "passes.h"
#include "soundtrack.h"
#include "take.h"
#include "text.h"
#include "variables.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

constexpr int kMostFps = 2000, kMostFramesWithoutLayers = 30;

enum class State { Idle, Arming, Ready, Starting, Recording, Failed, Finishing };
std::atomic<State> g_state{State::Idle};

std::mutex g_mutex; // guards everything below while the frame hook may run
take::Take g_take;
layers::List g_layers; // that are recorded besides the usual video
int g_framesWithoutLayers = 0;
int g_width = 0, g_height = 0;
int g_fps = 60, g_gameFps = 60; // frames for each second of the video, and of the match
std::atomic<unsigned long long> g_frames{0};
int g_armingTicks = 0;
bool g_hold = false, g_playDemo = false;
std::atomic<int> g_demoTick{0};
recorder::Result g_last;
std::vector<long> g_soundAtFrame; // samples in the game's WAV at each recorded frame
std::string g_error, g_wav, g_sound, g_oldFramerate;
looks::Variables g_variables, g_usualVariables; // for recordings, and what they are otherwise

bool EndsWith(const std::string &s, const char *suffix) {
    size_t n = strlen(suffix);
    return s.size() >= n && !strcasecmp(s.c_str() + s.size() - n, suffix);
}

encoder::Picture ReadBackBuffer() {
    const auto pixels = std::make_shared<std::vector<char>>(size_t(g_width) * g_height * 4);
    GLint fbo = 0, packBuffer = 0, readBuffer = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &fbo);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, 0);
    glGetIntegerv(GL_READ_BUFFER, &readBuffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glReadBuffer(GL_BACK);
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

void RemoveSound() {
    for (auto *p : {&g_wav, &g_sound})
        if (!p->empty()) unlink(p->c_str());
}

// Completes the files from whatever was recorded. The WAV must no longer be written to.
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
        if (!file.layer.empty() || !g_last.ok) console::Print("afx_record: %s %s\n", file.layer.empty() ? "saved until then:" : "and the layer", file.path.c_str());
    g_state = State::Idle;
}

void GiveBack() {
    engine::Exec("host_framerate " + g_oldFramerate);
    engine::AllowSlowFrames(false);
    background::Keep(background::kRecording, false);
    variables::Change(std::exchange(g_usualVariables, {}));
}

// Stops audio and restores time; Finish() runs once the engine has executed these commands.
void EndEngineRecording() {
    g_state = State::Finishing;
    { std::lock_guard<std::mutex> wait(g_mutex); } // a frame in progress completes first
    engine::Exec("endmovie");
    GiveBack();
    engine::Exec("afx_record _finish");
}

constexpr const char *kWrongCrf = "crf must be a whole number from 1 (best) to 51 (smallest file).";
constexpr const char *kUsage = "Usage: afx_record start <file> [fps] [h264|prores] [slow] [crf]\n       afx_record stop\n"
                               "       afx_record set\n       afx_record set <variable> <value>|default\n       afx_record set default";

std::string Start(const sdk::CCommand &args) {
    if (args.argc < 3 || args.argc > 7) return kUsage;
    std::string error;
    recorder::Settings settings;
    if (args.argc > 3) settings.fps = atoi(args.Arg(3));
    if (args.argc > 4) settings.preset = args.Arg(4);
    if (args.argc > 5) settings.slow = atoi(args.Arg(5));
    if (settings.slow < 1 || settings.slow > 10) return "slow must be a whole number from 1 to 10.";
    if (args.argc > 6 && !(settings.crf = atoi(args.Arg(6)))) return kWrongCrf;
    recorder::Begin(recorder::ResolvePath(args.Arg(2)), settings, false, error);
    return error;
}

std::string SettingCommand(const std::vector<std::string> &words) { // after "set"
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

} // namespace

namespace recorder {

const looks::Variables &VariablesNow() { return g_variables; }

std::string SetVariables(const looks::Variables &variables) {
    std::string error;
    if (g_state != State::Idle) return "wait until the recording is done.";
    if (!variables::Exist(variables, error)) return error + ".";
    g_variables = variables;
    return "";
}

// Relative names must not end up in the game folder, which is the current directory.
std::string ResolvePath(std::string p) {
    const char *home = getenv("HOME");
    if (p.rfind("~/", 0) == 0 && home) return home + p.substr(1);
    if (!p.empty() && p[0] == '/') return p;
    const char *dir = getenv("AFX_OUTPUT_DIR");
    return (dir ? std::string(dir) : std::string(home ? home : "") + "/Movies") + "/" + p;
}

bool Begin(const std::string &file, const Settings &settings, bool hold, std::string &error) {
    const auto &[fps, slow, preset, crf, speed] = settings;
    auto fail = [&](const std::string &why) { return error = why, false; };
    if (g_state != State::Idle) return fail("already recording.");
    if (fps < 1 || fps > kMostFps) return fail("fps must be between 1 and 2000.");
    if (slow < 1 || fps * slow > kMostFps) return fail("fps times slow must be at most 2000.");
    bool prores = preset == "prores";
    if (!prores && preset != "h264") return fail("unknown preset '" + preset + "'.");
    if (crf < 0 || crf > 51) return fail(kWrongCrf);
    if (prores && crf) return fail("prores has no crf; it always has the highest quality.");
    std::string out = file, ext = prores ? ".mov" : ".mp4";
    if (!EndsWith(out, ".mov") && !EndsWith(out, ".mp4")) out += ext;
    if (!EndsWith(out, ext.c_str())) return fail(preset + " files must end in " + ext + ".");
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
    files.preset = prores ? encoder::Preset::ProRes : encoder::Preset::H264;
    if (crf) files.quality.crf = crf;
    if (!speed.empty()) files.quality.speed = speed;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_take.Prepare(out, recorded, files, error)) return false;
        g_layers = recorded;
        g_framesWithoutLayers = 0;
        g_sound = out + ".part-sound";
        // The engine chooses the folder and the upper-case extension.
        g_wav = std::string(cwd) + "/csgo/afx_rec_" + std::to_string(getpid()) + ".WAV";
        g_fps = fps;
        g_gameFps = fps * slow;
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
double Seconds() { return g_frames / double(g_fps); }
void PlayDemoAtStart() { g_playDemo = true; }
void SetDemoTick(int tick) { g_demoTick = tick; }
double FrameSeconds() { return g_state == State::Idle ? 0 : 1.0 / g_gameFps; }

void Trigger() {
    if (g_state != State::Ready) return;
    g_state = State::Starting;
    g_frames = 0;
    g_take.Announce({g_wav, g_sound});
    engine::Exec("startmovie afx_rec_" + std::to_string(getpid()) + " wav");
    engine::Exec("afx_record _begin");
}

void Stop() {
    if (g_state == State::Recording) EndEngineRecording();
}

void Cancel() {
    if (g_state != State::Arming && g_state != State::Ready) return;
    GiveBack();
    g_state = State::Idle;
}

std::string Command(const sdk::CCommand &args) {
    std::string verb = args.Arg(1);
    if (verb == "start") return Start(args);
    if (verb == "set") return SettingCommand(text::Words(text::After(args.AllArgs(), 1)));
    if (verb == "_begin") { // internal: queued behind startmovie so picture and sound start together
        if (g_state == State::Starting) {
            g_state = State::Recording;
            if (g_playDemo) engine::Exec("demo_resume");
        }
        return "";
    }
    if (verb == "_finish") { // internal: queued behind endmovie so the WAV is complete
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
    if (g_state == State::Failed) EndEngineRecording();
    if (g_state == State::Arming && ++g_armingTicks == kPrepareFrames) {
        g_state = State::Ready;
        if (!g_hold) Trigger();
    }
}

void OnFrame(void *window) {
    if (g_state != State::Recording) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_state != State::Recording) return;

    using SizeFn = void (*)(void *, int *, int *);
    static auto drawableSize = reinterpret_cast<SizeFn>(dlsym(RTLD_DEFAULT, "SDL_GL_GetDrawableSize"));
    int w = 0, h = 0;
    if (drawableSize) drawableSize(window, &w, &h);
    const passes::Frame *drawn = g_layers.empty() ? nullptr : passes::Latest(layers::MakePlan(g_layers));
    if (!g_layers.empty() && !drawn) { // the first frames may come before the game draws on its main thread
        if (!g_take.IsOpen() && ++g_framesWithoutLayers < kMostFramesWithoutLayers) return;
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
    if (g_error.empty()) {
        std::vector<encoder::Picture> pictures = {ReadBackBuffer()};
        for (const layers::Layer &layer : g_layers) pictures.push_back(layerpictures::ForFile(layer, *drawn));
        if (g_take.WriteFrame(pictures, g_error)) {
            if (!g_frames++) g_last.firstTick = g_demoTick;
            g_last.lastTick = g_demoTick;
            g_soundAtFrame.push_back(std::max(0L, soundtrack::SampleCount(g_wav)));
        }
    }
    if (!g_error.empty()) g_state = State::Failed;
}

void OnExit() {
    State s = g_state.exchange(State::Finishing);
    if (s == State::Idle || s == State::Arming || s == State::Ready) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    // Half a clip of a job is of no use, and its file would be in the way when the job runs again.
    if (g_hold && g_error.empty()) g_error = "the game was closed";
    Finish();
}

} // namespace recorder
