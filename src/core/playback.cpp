#include "playback.h"
#include "engine.h"
#include <cstdlib>

namespace {

constexpr int kMenuPasses = 60;
constexpr int kPassesToLoad = 3000;
constexpr int kIndexFilesOfOthers = 130;

int g_passes = 0;
std::string g_open;
int g_loading = 0;

enum class Way { Arrived, Wanted, Going };
Way g_way = Way::Arrived;
int g_target = 0, g_going = 0;
bool g_playOn = false;

bool g_away = false;
bool g_voicesMuted = false;

void ApplyVoices() {
    std::string users;
    if (engine::GetCvar("voice_enable", users)) engine::OverrideCvar("voice_enable", g_away || g_voicesMuted ? 0 : atoi(users.c_str()));
}

}

namespace playback {

void Leave() {
    g_away = true;
    ApplyVoices();
}
void Arrive() {
    g_away = false;
    ApplyVoices();
}
void MuteVoices(bool on) {
    g_voicesMuted = on;
    ApplyVoices();
}

void Open(const std::string &file) {
    g_open = file;
    g_way = Way::Arrived;
}

void Jump(int tick, bool playOn) {
    g_target = tick;
    g_playOn = playOn;
    g_way = Way::Wanted;
}

bool Busy() { return !g_open.empty() || g_loading || g_way != Way::Arrived; }

void OnTick() {
    if (++g_passes < kMenuPasses) return;
    engine::Demo demo = engine::GetDemo();
    if (!g_open.empty()) {
        engine::OverrideCvar("demo_index", 1);
        engine::OverrideCvar("demo_index_max_other", kIndexFilesOfOthers);
        engine::Exec("playdemo \"" + g_open + "\"");
        g_open.clear();
        g_loading = kPassesToLoad;
        return;
    }
    const bool ready = demo.playing && demo.inGame && demo.tick > 0;
    if (g_loading) {
        if (--g_loading > kPassesToLoad - 10 || !ready) return;
        g_loading = 0;
    }
    if (g_way == Way::Wanted) {
        if (!ready) return void(g_way = Way::Arrived);
        Leave();
        engine::Exec("demo_pause");
        engine::Exec("demo_gototick " + std::to_string(g_target) + " 0 0");
        g_way = Way::Going;
        g_going = 0;
    } else if (g_way == Way::Going) {
        if (++g_going < 5 || !demo.inGame) return;
        Arrive();
        if (g_playOn) engine::Exec("demo_resume");
        g_way = Way::Arrived;
    }
}

}
