// Whose kills are shown and which sounds are heard, without the game.
#include "../src/core/console.h"
#include "../src/core/engine.h"
#include "../src/core/killfeed.h"
#include "../src/core/mute.h"
#include "../src/core/playback.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

static engine::Kill (*g_shows)(int) = nullptr;
static bool (*g_expires)() = nullptr;
static bool (*g_plays)(const char *) = nullptr;
static bool g_supported = false, g_voicesMuted = false;
static char g_printed[512];

namespace engine {
std::vector<Player> GetPlayers() { return {{76561198000000001, "a", 3}, {76561198000000002, "b", 4}}; }
bool HookKills(Kill (*shows)(int), bool (*expires)()) { return g_shows = shows, g_expires = expires, g_supported; }
bool HookSounds(bool (*plays)(const char *)) { return g_plays = plays, g_supported; }
} // namespace engine
void playback::MuteVoices(bool on) { g_voicesMuted = on; }
void console::Print(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(g_printed, sizeof g_printed, format, args);
    va_end(args);
}

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}
static std::string Run(std::string (*command)(const sdk::CCommand &), std::initializer_list<const char *> words) {
    sdk::CCommand args{};
    for (const char *word : words) args.argv[args.argc++] = word;
    return command(args);
}
static std::string Kills(std::initializer_list<const char *> words) { return Run(killfeed::Command, words); }
static std::string Mute(std::initializer_list<const char *> words) { return Run(mute::Command, words); }

int main() {
    using engine::Kill;
    const char *k = "afx_killfeed", *m = "afx_mute";
    Expect("another game version is reported", !Kills({k, "keep", "on"}).empty() && !killfeed::Now().keep && !Mute({m, "radio"}).empty() && mute::Now().empty());
    Expect("the usual state always works", Kills({k, "all"}).empty() && Mute({m, "none"}).empty());
    g_supported = true;

    Expect("one player", Kills({k, "player", "76561198000000002"}).empty() && g_shows(4) == Kill::Marked);
    Expect("nobody else, nor the world", g_shows(3) == Kill::Hidden && g_shows(0) == Kill::Hidden);
    for (const char *wrong : {"5", "76561197960265728", "7656119800000000a", "76561202255233025", ""})
        Expect(wrong, !Kills({k, "player", wrong}).empty() && killfeed::Now().player == 76561198000000002);
    Expect("kills stay", g_expires() && Kills({k, "keep", "on"}).empty() && !g_expires());
    Kills({k});
    Expect("shows the choice", strstr(g_printed, "76561198000000002") && strstr(g_printed, "stay"));
    killfeed::Block(true);
    Expect("blocks everything", g_shows(4) == Kill::Hidden);
    killfeed::Block(false);
    Expect("everybody again", Kills({k, "all"}).empty() && g_shows(3) == Kill::Shown && killfeed::Now().keep);
    Expect("mistakes show the usage", Kills({k, "keep", "maybe"}).rfind("Usage:", 0) == 0 && Kills({k, "all", "x"}).rfind("Usage:", 0) == 0);

    const char *radio = "+player\\vo\\leet\\Radio_LetsGo02.wav", *legacy = "radio/legacy_whoo.wav", *winner = "+radio/ctwin.wav",
               *music = "*music/valve_csgo_01/wonround.mp3", *shot = "~weapons/ak47/ak47_01.wav", *place = "ambient/dust2/music_attribution_01.wav";
    Expect("radio", Mute({m, "radio"}).empty() && !g_plays(radio) && !g_plays(legacy) && g_plays(winner) && g_plays(music) && g_plays(shot) && !g_voicesMuted);
    Expect("announcer and music", Mute({m, "music", "announcer"}).empty() && g_plays(radio) && g_plays(legacy) && !g_plays(winner) && !g_plays(music) && g_plays(place));
    const std::string problem = Mute({m, "radio", "steps"});
    Expect("an unknown kind changes nothing", problem.find("steps") != std::string::npos && problem.find("announcer") != std::string::npos && mute::Now().size() == 2);
    Expect("voices", Mute({m, "voice"}).empty() && g_voicesMuted && g_plays(radio));
    Expect("everything again", Mute({m, "none"}).empty() && !g_voicesMuted && g_plays(radio) && g_plays(music));
    return g_failed != 0;
}
