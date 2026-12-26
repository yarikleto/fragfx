#include "jobs.h"
#include "camera.h"
#include "console.h"
#include "engine.h"
#include "hud.h"
#include "recorder.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

// The loading screen fades out over the demo's first seconds, in real time.
constexpr double kLoadingScreenSeconds = 5;
constexpr double kSpareSeconds = 0.1; // between preparing the recorder and the clip, for a slow frame
constexpr uint64_t kSteamIdBase = 76561197960265728ull; // SteamID64 of account 0

struct Clip {
    int number = 0, start = 0, end = 0, slow = 1;
    unsigned account = 0; // the player whose view is shown, unless there is a camera path
    std::vector<campath::Point> path;
    std::string hud, output;
};

enum class Step { Inactive, Menu, Loading, Next, Seeking, Waiting, Recording, LastFrame, Finishing, Done };
Step g_step = Step::Inactive;
int g_passes = 0;      // main-loop passes in this step
int g_moved = 0;       // passes in this step in which the demo advanced
int g_lastTick = 0;
bool g_viewShown = false, g_otherView = false; // the clip began before the chosen view was fully there
std::chrono::steady_clock::time_point g_entered;
size_t g_next = 0;     // index of the clip after the current one
std::string g_failure; // why the current clip cannot be used even though it was recorded

std::string g_demo, g_preset = "h264", g_statusPath;
int g_fps = 60;
double g_tickRate = 64;
std::vector<Clip> g_clips;

void Report(const std::string &line) {
    if (FILE *f = fopen(g_statusPath.c_str(), "a")) {
        fprintf(f, "%s\n", line.c_str());
        fclose(f);
    }
}

// Written only when something moved, so the runner can tell a stuck game from a slow one.
void ReportProgress(const engine::Demo &demo) {
    static int passes = 0;
    static std::string last;
    if (++passes % 30) return;
    std::string tick = std::to_string(demo.tick);
    std::string now = g_step == Step::Recording
                          ? "recording " + std::to_string(g_clips[g_next - 1].number) + " " + tick
                          : "progress " + std::to_string(int(g_step)) + " " + std::to_string(g_next) + " " + tick;
    if (now != last) Report(now);
    last = now;
}

bool Load() {
    const char *plan = getenv("AFX_JOB"), *status = getenv("AFX_JOB_STATUS");
    if (!plan || !status) return false;
    g_statusPath = status;
    std::ifstream in(plan);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string key;
        words >> key;
        if (key == "demo") g_demo = line.substr(5);
        else if (key == "fps") words >> g_fps;
        else if (key == "preset") words >> g_preset;
        else if (key == "tickrate") words >> g_tickRate;
        else if (key == "clip") {
            Clip c;
            words >> c.number >> c.start >> c.end >> c.account >> c.hud >> c.slow;
            std::getline(words >> std::ws, c.output);
            g_clips.push_back(c);
        } else if (key == "point" && !g_clips.empty()) { // belongs to the clip before it
            campath::Point p;
            words >> p.tick;
            for (double &v : p.view.position) words >> v;
            for (double &v : p.view.angles) words >> v;
            words >> p.view.fov;
            g_clips.back().path.push_back(p);
        }
    }
    return !g_demo.empty() && !g_clips.empty();
}

void Enter(Step step) {
    g_step = step;
    g_passes = g_moved = 0;
    g_entered = std::chrono::steady_clock::now();
}

double SecondsInStep() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_entered).count();
}

const Clip &Current() { return g_clips[g_next - 1]; }

void Fail(const std::string &why) {
    std::string text = why;
    std::replace(text.begin(), text.end(), '\n', ' ');
    Report("failed " + std::to_string(Current().number) + " " + text);
    Enter(Step::Next);
}

// Empty if the clip's player is in the demo at this point.
std::string MissingPlayer() {
    std::string list;
    for (auto &p : engine::GetPlayers()) {
        if (p.steamId == kSteamIdBase + Current().account) return "";
        list += (list.empty() ? "" : ", ") + p.name + " (" + std::to_string(p.steamId) + ")";
    }
    return "player " + std::to_string(kSteamIdBase + Current().account) +
           " is not in the demo at this point. Players: " + (list.empty() ? "none" : list);
}

// After a jump the game plays the voice chat and sounds of the skipped part all at once, very loud, and that
// can last into the clip. So voices are off during the jump, and other sounds are stopped after it.
void PlayVoices(bool on) {
    std::string users;
    if (engine::GetCvar("voice_enable", users)) engine::OverrideCvar("voice_enable", on ? atoi(users.c_str()) : 0);
}

void StartClip() {
    std::string error;
    camera::Off();
    if (g_next == g_clips.size()) {
        hud::Set("full", error);
        Report("finished");
        engine::Exec("quit");
        return Enter(Step::Done);
    }
    const Clip &c = g_clips[g_next++];
    g_failure.clear();
    g_viewShown = false;
    // Two seconds of lead-in let the game settle on the player's view and the recorder get ready.
    int target = std::max(1, c.start - int(2 * g_tickRate));
    PlayVoices(false);
    engine::Exec("spec_autodirector 0");
    if (!hud::Set(c.hud, error)) return Fail(error);
    if (!c.path.empty()) {
        if (!camera::Play(c.path, error)) return Fail(error);
    } else {
        engine::Exec("spec_mode " + std::to_string(engine::kFirstPerson));
        engine::Exec("spec_lock_to_accountid " + std::to_string(c.account));
    }
    engine::Exec("demo_gototick " + std::to_string(target) + " 0 0");
    Enter(Step::Seeking);
}

} // namespace

namespace jobs {

void OnTick() {
    static bool active = Load();
    if (!active) return;
    if (g_step == Step::Inactive) {
        Report("progress loaded");
        Enter(Step::Menu);
    }

    engine::Demo demo = engine::GetDemo();
    recorder::SetDemoTick(demo.tick);
    g_passes++;
    if (demo.tick != g_lastTick) g_moved++;
    g_lastTick = demo.tick;
    ReportProgress(demo);

    const bool running = demo.playing && demo.inGame;
    const double ticksPerFrame = g_tickRate / (g_fps * (g_next ? Current().slow : 1));
    std::string error;

    switch (g_step) {
    case Step::Menu: // the menu has to finish appearing before it accepts a demo
        if (g_passes < 60) return;
        engine::Exec("playdemo \"" + g_demo + "\"");
        return Enter(Step::Loading);

    case Step::Loading:
        if (!running) Enter(Step::Loading); // count from when the demo is on screen
        else if (g_moved > 60 && SecondsInStep() > kLoadingScreenSeconds) Enter(Step::Next);
        return;

    case Step::Next: return StartClip();

    case Step::Seeking:
        // The command runs in the next pass; afterwards wait until the demo plays on from there.
        if (g_passes < 10) return void(g_moved = 0);
        if (!running || demo.tick < Current().start - int(2 * g_tickRate) || demo.tick >= Current().start) {
            g_moved = 0;
            if (running && g_passes > 3000) Fail("could not reach the start of the clip in the demo");
            return;
        }
        if (g_moved < 5) return;
        if (Current().path.empty() && !(error = MissingPlayer()).empty()) return Fail(error);
        engine::Exec("stopsound");
        PlayVoices(true);
        return Enter(Step::Waiting);

    case Step::Waiting:
        // spec_lock_to_accountid alone takes seconds to switch; ask directly until the view is right.
        g_otherView = Current().path.empty() ? engine::GetWatchedPlayer() != kSteamIdBase + Current().account
                                             : !camera::Playing();
        if (g_otherView && Current().path.empty() && g_passes % 10 == 1)
            engine::Exec("spec_player_by_accountid " + std::to_string(Current().account));
        if (!g_otherView && !g_viewShown) {
            g_viewShown = true;
            console::Print("job: clip %d shows the chosen view from tick %d\n", Current().number, demo.tick);
        }
        // The recorder fixes the frame rate, and the game then runs faster than real time but its sound does not.
        // So start it as late as possible, or the clip begins with the sound of an earlier moment.
        if (recorder::IsIdle()) {
            const int frames = recorder::kPrepareFrames + recorder::kTriggerFrames;
            if (demo.tick + std::ceil(frames * ticksPerFrame + kSpareSeconds * g_tickRate) < Current().start) return;
            if (!recorder::Begin(Current().output, g_fps, Current().slow, g_preset, true, error)) return Fail(error);
        }
        if (demo.tick + std::ceil(recorder::kTriggerFrames * ticksPerFrame) < Current().start) return;
        if (!recorder::Ready()) {
            recorder::Cancel();
            return Fail("the recorder was not ready at the start of the clip");
        }
        recorder::Trigger();
        return Enter(Step::Recording);

    case Step::Recording:
        if (!running) g_failure = "the demo ended before the clip did";
        if (!running || recorder::IsIdle()) return Enter(Step::LastFrame);
        if (demo.tick >= Current().end) Enter(Step::LastFrame); // this frame is still recorded
        return;

    case Step::LastFrame:
        Report("saving " + std::to_string(Current().number)); // the game does nothing else until the video is there
        recorder::Stop();
        return Enter(Step::Finishing);

    case Step::Finishing: {
        if (!recorder::IsIdle()) return;
        const recorder::Result &r = recorder::Last();
        if (!r.ok) return Fail(r.error);
        if (r.firstTick > Current().start) g_failure = "recording began after the start of the clip";
        if (!g_failure.empty()) {
            remove(Current().output.c_str());
            return Fail(g_failure);
        }
        std::ostringstream line;
        line << "done " << Current().number << ' ' << r.frames << ' ' << r.width << ' ' << r.height << ' '
             << r.firstTick << ' ' << r.lastTick << ' ' << g_otherView;
        Report(line.str());
        return Enter(Step::Next);
    }

    case Step::Inactive:
    case Step::Done: return;
    }
}

} // namespace jobs
