#include "recorder.h"
#include "background.h"
#include "console.h"
#include "encoder.h"
#include "engine.h"
#include "note.h"
#include "soundtrack.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#ifdef __APPLE__
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#endif

namespace {

constexpr int kMostFps = 2000;

enum class State { Idle, Arming, Ready, Starting, Recording, Failed, Finishing };
std::atomic<State> g_state{State::Idle};

std::mutex g_mutex; // guards everything below while the frame hook may run
encoder::VideoPipe g_pipe;
std::vector<char> g_pixels;
int g_width = 0, g_height = 0;
int g_fps = 60, g_gameFps = 60; // frames for each second of the video, and of the match
std::atomic<unsigned long long> g_frames{0};
int g_armingTicks = 0;
bool g_hold = false, g_playDemo = false;
std::atomic<int> g_demoTick{0};
recorder::Result g_last;
std::vector<long> g_soundAtFrame; // samples in the game's WAV at each recorded frame
encoder::Preset g_preset = encoder::Preset::H264;
encoder::Quality g_quality;
std::string g_error, g_ffmpeg, g_out, g_part, g_muxed, g_log, g_wav, g_sound, g_oldFramerate;

bool Exists(const std::string &p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

bool EndsWith(const std::string &s, const char *suffix) {
    size_t n = strlen(suffix);
    return s.size() >= n && !strcasecmp(s.c_str() + s.size() - n, suffix);
}

void ReadBackBuffer() {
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
    glReadPixels(0, 0, g_width, g_height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, g_pixels.data());
    glReadBuffer(readBuffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, fbo);
    glPopClientAttrib();
}

void RemoveTemporaryFiles() {
    for (auto *p : {&g_part, &g_muxed, &g_log, &g_wav, &g_sound})
        if (!p->empty()) unlink(p->c_str());
    note::Remove();
}

// Completes the file from whatever was recorded. The WAV must no longer be written to.
void Finish() {
    std::string error = g_error;
    bool ok = error.empty() && g_pipe.Close(error);
    if (ok && !g_frames) ok = false, error = "no frames were rendered";
    double seconds = double(g_frames) / g_fps;
    bool sound = ok && soundtrack::SampleCount(g_wav) > 0;
    if (sound) ok = soundtrack::Align(g_wav, g_soundAtFrame, g_gameFps, g_sound, error);
    if (ok) ok = encoder::Mux(g_ffmpeg, g_part, sound ? g_sound : "", g_muxed, g_log, seconds, g_gameFps / g_fps, g_preset,
                              error);
    if (ok && Exists(g_out)) ok = false, error = g_out + " was created by something else meanwhile";
    if (ok && rename(g_muxed.c_str(), g_out.c_str())) ok = false, error = strerror(errno);
    if (ok) console::Print("afx_record: saved %s (%llu frames, %.3f s, %dx%d, %d fps%s)\n", g_out.c_str(), g_frames.load(), seconds,
                           g_width, g_height, g_fps, sound ? "" : ", no sound: the demo was paused");
    else {
        std::string ignored;
        g_pipe.Close(ignored);
        console::Print("afx_record: recording failed: %s\n", error.c_str());
    }
    RemoveTemporaryFiles();
    g_last.ok = ok;
    g_last.error = ok ? "" : error;
    g_last.file = g_out;
    g_last.seconds = seconds;
    g_last.frames = g_frames;
    g_last.width = g_width;
    g_last.height = g_height;
    g_state = State::Idle;
}

// Stops audio and restores time; Finish() runs once the engine has executed these commands.
void EndEngineRecording() {
    g_state = State::Finishing;
    { std::lock_guard<std::mutex> wait(g_mutex); } // a frame in progress completes first
    engine::Exec("endmovie");
    engine::Exec("host_framerate " + g_oldFramerate);
    engine::AllowSlowFrames(false);
    background::Keep(background::kRecording, false);
    engine::Exec("afx_record _finish");
}

constexpr const char *kWrongCrf = "crf must be a whole number from 1 (best) to 51 (smallest file).";
constexpr const char *kUsage = "Usage: afx_record start <file> [fps] [h264|prores] [slow] [crf]\n       afx_record stop";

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

} // namespace

namespace recorder {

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
    if (Exists(out)) return fail(out + " already exists.");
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
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_ffmpeg = ffmpeg;
        g_out = out;
        g_part = out + ".part-video";
        g_muxed = out + ".part";
        g_log = out + ".part-log";
        g_sound = out + ".part-sound";
        // The engine chooses the folder and the upper-case extension.
        g_wav = std::string(cwd) + "/csgo/afx_rec_" + std::to_string(getpid()) + ".WAV";
        g_fps = fps;
        g_gameFps = fps * slow;
        g_preset = prores ? encoder::Preset::ProRes : encoder::Preset::H264;
        g_quality = {};
        if (crf) g_quality.crf = crf;
        if (!speed.empty()) g_quality.speed = speed;
        g_frames = 0;
        g_soundAtFrame.clear();
        g_armingTicks = 0;
        g_hold = hold;
        g_playDemo = false;
        g_last = Result();
        g_error.clear();
        RemoveTemporaryFiles();
    }
    engine::Exec("host_framerate " + std::to_string(fps * slow));
    if (!engine::AllowSlowFrames(true))
        console::Print("afx_record: if this computer is busy, the movement in the video may be jerky.\n");
    if (!background::Keep(background::kRecording, true))
        console::Print("afx_record: keep the game window in front, or the recording will have no sound.\n");
    g_state = State::Arming;
    console::Print("afx_record: recording to %s\n", out.c_str());
    return true;
}

bool Ready() { return g_state == State::Ready; }
bool IsIdle() { return g_state == State::Idle; }
const Result &Last() { return g_last; }
bool IsRecording() { return g_state == State::Recording; }
double Seconds() { return double(g_frames) / g_fps; }
void PlayDemoAtStart() { g_playDemo = true; }
void SetDemoTick(int tick) { g_demoTick = tick; }
double FrameSeconds() { return g_state == State::Idle ? 0 : 1.0 / g_gameFps; }

void Trigger() {
    if (g_state != State::Ready) return;
    g_state = State::Starting;
    note::Write({g_hold ? "" : g_out, g_part, g_muxed, {g_log, g_wav, g_sound}});
    engine::Exec("startmovie afx_rec_" + std::to_string(getpid()) + " wav");
    engine::Exec("afx_record _begin");
}

void Stop() {
    if (g_state == State::Recording) EndEngineRecording();
}

void Cancel() {
    if (g_state != State::Arming && g_state != State::Ready) return;
    engine::Exec("host_framerate " + g_oldFramerate);
    engine::AllowSlowFrames(false);
    background::Keep(background::kRecording, false);
    g_state = State::Idle;
}

std::string Command(const sdk::CCommand &args) {
    std::string verb = args.Arg(1);
    if (verb == "start") return Start(args);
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
    if (!g_pipe.IsOpen()) {
        g_width = w;
        g_height = h;
        if (w <= 0 || h <= 0) g_error = "unknown window size";
        else {
            g_pixels.resize(size_t(w) * h * 4);
            g_pipe.Open(g_ffmpeg, g_part, g_log, w, h, g_fps, g_preset, g_quality, g_error);
        }
    } else if (w != g_width || h != g_height) {
        g_error = "the game's resolution changed";
    }
    if (g_error.empty()) {
        ReadBackBuffer();
        if (g_pipe.Write(g_pixels.data(), g_pixels.size(), g_error)) {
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
