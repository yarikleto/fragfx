#include "jobs.h"
#include "camera.h"
#include "console.h"
#include "engine.h"
#include "hud.h"
#include "killfeed.h"
#include "layering.h"
#include "mute.h"
#include "pathfile.h"
#include "playback.h"
#include "recorder.h"
#include "text.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace {

// The loading screen fades out over the demo's first seconds, in real time.
constexpr double kLoadingScreenSeconds = 5;
constexpr double kSpareSeconds = 0.1; // between preparing the recorder and the clip, for a slow frame
constexpr std::chrono::milliseconds kReportEvery(500);
constexpr int kLateStarts = 3;        // a busy computer can have slower frames; then the clip starts again

struct Clip {
    int number = 0, start = 0, end = 0, slow = 1;
    unsigned account = 0; // the player whose view is shown, unless there is a camera path
    campath::Path path;
    std::string hud, output;
    killfeed::Choice kills;
    struct Fake {
        int tick;
        killrules::Options kill;
    };
    std::vector<Fake> fakes; // by tick
    mute::Choice muted;
    layers::List layers;
    std::vector<std::pair<std::string, std::string>> settings; // names and values of the game's variables
};

enum class Step { Inactive, Menu, Loading, Next, Seeking, Waiting, Recording, LastFrame, Finishing, Done };
Step g_step = Step::Inactive;
int g_passes = 0;      // main-loop passes in this step
int g_moved = 0;       // passes in this step in which the demo advanced
int g_lastTick = 0;
bool g_viewShown = false, g_otherView = false; // the clip began before the chosen view was fully there
std::chrono::steady_clock::time_point g_entered;
size_t g_next = 0;     // index of the clip after the current one
size_t g_nextFake = 0;
int g_lateStarts = 0;
std::string g_failure; // why the current clip cannot be used even though it was recorded

std::string g_demo, g_statusPath;
recorder::Settings g_video; // slow is set for each clip
std::map<std::string, std::string> g_usersSettings; // the values before the job, of all that it has changed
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
    static auto told = std::chrono::steady_clock::now();
    static std::string last;
    const auto moment = std::chrono::steady_clock::now();
    if (moment - told < kReportEvery) return;
    told = moment;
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
        else if (key == "fps") words >> g_video.fps;
        else if (key == "preset") words >> g_video.preset;
        else if (key == "crf") words >> g_video.crf;
        else if (key == "speed") words >> g_video.speed;
        else if (key == "tickrate") words >> g_tickRate;
        else if (key == "clip") {
            Clip c;
            words >> c.number >> c.start >> c.end >> c.account >> c.hud >> c.slow;
            std::getline(words >> std::ws, c.output);
            g_clips.push_back(c);
        } else if (g_clips.empty()) {
            continue;
        } else if (key == "killfeed") { // this and the following belong to the clip before them
            words >> g_clips.back().kills.player >> g_clips.back().kills.keep;
        } else if (key == "mark") {
            words >> g_clips.back().kills.mark;
        } else if (key == "seconds") {
            words >> g_clips.back().kills.seconds >> g_clips.back().kills.ownSeconds;
        } else if (key == "rule") {
            killrules::Options rule;
            std::string error;
            if (!killrules::ReadRule(text::After(line, 1), rule, error)) return false;
            g_clips.back().kills.rules.push_back(rule);
        } else if (key == "fake") {
            Clip::Fake fake{};
            std::string error;
            words >> fake.tick;
            if (!killrules::ReadFake(text::After(line, 2), fake.kill, error)) return false;
            g_clips.back().fakes.push_back(fake);
        } else if (key == "mute") {
            for (std::string kind; words >> kind;) g_clips.back().muted.kinds.push_back(kind);
        } else if (key == "mutename") {
            g_clips.back().muted.names.push_back(text::After(line, 1));
        } else if (key == "layer") {
            std::string error;
            if (!layers::Read(g_clips.back().layers, text::After(line, 1), error)) return false;
        } else if (key == "set") {
            std::string name, value;
            words >> name;
            std::getline(words >> std::ws, value);
            g_clips.back().settings.push_back({name, value});
        } else if (key == "path") {
            std::string error;
            if (!pathfile::FromJson(text::After(line, 1), g_clips.back().path, error)) return false;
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

// Empty if the player is in the demo at this point.
std::string MissingPlayer(uint64_t player) {
    std::string list;
    for (auto &p : engine::GetPlayers()) {
        if (p.steamId == player) return "";
        if (!p.steamId) continue;
        list += (list.empty() ? "" : ", ") + p.name + " (" + std::to_string(p.steamId) + ")";
    }
    return "player " + std::to_string(player) + " is not in the demo at this point. Players: " + (list.empty() ? "none" : list);
}

std::string SetCommand(const std::string &name, const std::string &value) { return name + " \"" + value + "\""; }

// The game saves its settings when it quits, which can also happen in the middle of a clip.
void RestoreAtQuit() {
    for (const auto &[name, value] : g_usersSettings) engine::ExecNow(SetCommand(name, value));
}

bool SetForClip(const Clip &c, std::string &error) {
    static bool hooked = false;
    if (!c.settings.empty() && !hooked && !(hooked = engine::HookQuit(RestoreAtQuit)))
        return error = "game settings cannot be changed in this game version", false;
    for (const auto &[name, value] : c.settings) {
        std::string users;
        if (!engine::GetCvar(name.c_str(), users)) return error = "the game does not know the setting " + name, false;
        g_usersSettings.insert({name, users});
        engine::Exec(SetCommand(name, value));
    }
    return true;
}

// Names the first setting that the game has not taken over.
std::string RefusedSetting() {
    for (const auto &[name, value] : Current().settings) {
        std::string now;
        engine::GetCvar(name.c_str(), now);
        char *end = nullptr;
        const double wanted = strtod(value.c_str(), &end);
        const bool number = !value.empty() && !*end;
        if (now != value && !(number && wanted == strtod(now.c_str(), nullptr)))
            return "the game does not accept " + value + " for the setting " + name + "; it stays at " + now;
    }
    return "";
}

void StartClip() {
    std::string error;
    camera::Off();
    for (const auto &[name, value] : g_usersSettings) engine::Exec(SetCommand(name, value));
    if (g_next == g_clips.size()) {
        hud::Set("full", error);
        layering::Set({}, error);
        Report("finished");
        engine::Exec("quit");
        return Enter(Step::Done);
    }
    const Clip &c = g_clips[g_next++];
    g_failure.clear();
    g_viewShown = false;
    // Two seconds of lead-in let the game settle on the player's view and the recorder get ready.
    int target = std::max(1, c.start - int(2 * g_tickRate));
    playback::Leave();
    engine::Exec("spec_autodirector 0");
    // Kills are kept from the first frame on, so none of the seconds before the clip may appear.
    killfeed::Block(c.kills.keep);
    killfeed::Choice kills = c.kills;
    kills.keep = false;
    g_nextFake = 0;
    if (!hud::Set(c.hud, error) || !killfeed::Set(kills, error) || !mute::Set(c.muted, error) || !layering::Set(c.layers, error) || !SetForClip(c, error))
        return Fail(error);
    if (!c.path.points.empty()) {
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
    const double ticksPerFrame = g_tickRate / (g_video.fps * (g_next ? Current().slow : 1));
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
        if (Current().path.points.empty()) error = MissingPlayer(engine::kFirstSteamId + Current().account);
        for (uint64_t player : {Current().kills.player, Current().kills.mark})
            if (error.empty() && player) error = MissingPlayer(player);
        if (error.empty()) error = RefusedSetting();
        if (!error.empty()) return Fail(error);
        playback::Arrive();
        return Enter(Step::Waiting);

    case Step::Waiting:
        // spec_lock_to_accountid alone takes seconds to switch; ask directly until the view is right.
        g_otherView = Current().path.points.empty() ? engine::GetWatchedPlayer() != engine::kFirstSteamId + Current().account
                                             : !camera::Playing();
        if (g_otherView && Current().path.points.empty() && g_passes % 10 == 1)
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
            g_video.slow = Current().slow;
            if (!recorder::Begin(Current().output, g_video, true, error)) return Fail(error);
        }
        if (demo.tick + std::ceil(recorder::kTriggerFrames * ticksPerFrame) < Current().start) return;
        if (!recorder::Ready()) {
            recorder::Cancel();
            if (g_lateStarts++ < kLateStarts) {
                g_next--;
                return Enter(Step::Next);
            }
            g_lateStarts = 0;
            return Fail("the recorder was not ready at the start of the clip");
        }
        g_lateStarts = 0;
        recorder::Trigger();
        killfeed::Set(Current().kills, error);
        killfeed::Block(false);
        return Enter(Step::Recording);

    case Step::Recording:
        if (!running) g_failure = "the demo ended before the clip did";
        if (!running || recorder::IsIdle()) return Enter(Step::LastFrame);
        for (const auto &fakes = Current().fakes; g_nextFake < fakes.size() && demo.tick >= fakes[g_nextFake].tick; g_nextFake++)
            if (!killfeed::ShowFake(fakes[g_nextFake].kill, error)) g_failure = "made-up kill: " + error;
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
            take::Remove(r.saved);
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
