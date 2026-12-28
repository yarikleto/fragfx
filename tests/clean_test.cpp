// Whose kills are shown and which sounds are heard, without the game.
#include "../src/core/console.h"
#include "../src/core/engine.h"
#include "../src/core/killfeed.h"
#include "../src/core/mute.h"
#include "../src/core/playback.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

static engine::KillFeed g_feed;
static bool (*g_plays)(const char *) = nullptr;
static bool g_supported = false, g_voicesMuted = false;
static std::string g_printed;
static std::vector<killrules::Change> g_madeUp;
static engine::Demo g_demo;
static int g_watched = 4;

static constexpr uint64_t kA = 76561198000000001, kB = 76561198000000002;
namespace engine {
std::vector<Player> GetPlayers() { return {{kA, "a", 3, 1, 1}, {kB, "b", 4, 6, 2}, {0, "bot", 5, 0, 3}}; }
int GetWatchedUserId() { return g_watched; }
Demo GetDemo() { return g_demo; }
bool HookKills(const KillFeed &feed) { return g_feed = feed, g_supported; }
void ShowKill(const killrules::Change &kill) { g_madeUp.push_back(kill); }
bool HookSounds(bool (*plays)(const char *)) { return g_plays = plays, g_supported; }
} // namespace engine
void playback::MuteVoices(bool on) { g_voicesMuted = on; }
void console::Print(const char *format, ...) {
    char line[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    g_printed += line;
}

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}
static std::string Run(std::string (*command)(const sdk::CCommand &), const std::string &line) {
    sdk::CCommand args{};
    strcpy(args.argSBuffer, ("x " + line).c_str());
    args.argv0Size = 2;
    g_printed.clear();
    return command(args);
}
static std::string Kills(const std::string &line) { return Run(killfeed::Command, line); }
static std::string Mute(const std::string &line) { return Run(mute::Command, line); }
static bool Has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

using namespace killrules;

static Kill MakeKill(int killer, int victim, const char *weapon, std::initializer_list<Flag> flags = {}, int helper = 0) {
    Kill kill{{killer, victim, helper}, weapon, {}};
    for (Flag flag : flags) kill.flags[flag] = true;
    return kill;
}
static bool Fits(const std::string &conditions, const Kill &kill) {
    const bool taken = Kills("rule clear").empty() && Kills("rule add show=no " + conditions).empty();
    if (!taken) printf("     refused: %s\n", conditions.c_str());
    return taken && !g_feed.change(kill).show;
}
static Change After(const std::string &rule, const Kill &kill) {
    const std::string problem = Kills("rule clear") + Kills("rule add " + rule);
    if (!problem.empty()) printf("     %s\n", problem.c_str());
    return g_feed.change(kill);
}

static void Usual() {
    Expect("another game version is reported", !Kills("keep on").empty() && !killfeed::Now().keep && !Mute("radio").empty() && mute::Now().kinds.empty());
    Expect("in every command", !Kills("rule add weapon=awp show=no").empty() && !Kills("numbers on").empty() && !Kills("fake victim=#3 weapon=awp").empty() && !Mute("add x").empty());
    Expect("the usual state always works", Kills("all").empty() && Mute("none").empty());
    g_supported = true;
    const Kill byA = MakeKill(3, 4, "ak47"), byB = MakeKill(4, 3, "ak47"), byNobody = MakeKill(0, 4, "world");
    auto marked = [](const Kill &kill, Role role) { return g_feed.change(kill).marks[role].value_or(false); };

    Expect("one player", Kills("player 76561198000000002").empty() && g_feed.change(byB).show && marked(byB, kKiller) && !marked(byB, kVictim));
    Expect("nobody else, nor the world", !g_feed.change(byA).show && !g_feed.change(byNobody).show);
    for (const char *wrong : {"5", "76561197960265728", "7656119800000000a", "76561202255233025", "#9", "key:7", "key:12", "#5", "none"})
        Expect(wrong, !Kills(std::string("player ") + wrong).empty() && killfeed::Now().player == kB);
    Expect("other ways to name a player", Kills("player #3").empty() && killfeed::Now().player == kA && Kills("player key:6").empty() && killfeed::Now().player == kB);
    g_watched = 3;
    Expect("the watched player", Kills("player watched").empty() && killfeed::Now().player == kA);
    Expect("says how to see who is there", Has(Kills("player #9"), "afx_killfeed players") && Has(Kills("player #5"), "bot"));
    Kills("players");
    Expect("lists the players", Has(g_printed, "#3") && Has(g_printed, "key:6") && Has(g_printed, "76561198000000002") && Has(g_printed, "bot"));

    Kills("player #4");
    Expect("kills stay", g_feed.expires() && Kills("keep on").empty() && !g_feed.expires());
    Kills("");
    Expect("shows the choice", Has(g_printed, "76561198000000002") && Has(g_printed, "stay"));
    killfeed::Block(true);
    Expect("blocks everything", !g_feed.change(byB).show);
    killfeed::Block(false);
    Expect("everybody again", Kills("all").empty() && g_feed.change(byA).show && !g_feed.change(byA).marks[kKiller] && killfeed::Now().keep);
    for (const char *wrong : {"keep maybe", "all x", "x", "keep", "rule", "rule add", "rule edit 1", "rule x", "numbers maybe"})
        Expect(wrong, !Kills(wrong).rfind("Usage:", 0));

    Expect("marks one of two", Kills("mark #3").empty() && g_feed.change(byA).show && marked(byA, kKiller) && !marked(byA, kVictim) && g_feed.change(byB).show && !marked(byB, kKiller));
    Expect("marks deaths and help too", marked(byB, kVictim) && marked(MakeKill(4, 5, "awp", {}, 3), kHelper));
    Expect("marks nobody", Kills("mark none").empty() && !g_feed.change(byA).marks[kKiller]);

    Expect("seconds", Kills("seconds 3").empty() && Kills("own-seconds 10.5").empty() && g_feed.seconds().usual == 3 && g_feed.seconds().own == 10.5);
    for (const char *wrong : {"seconds 0", "seconds -1", "seconds 1s", "seconds 4000", "own-seconds nan"}) Expect(wrong, !Kills(wrong).empty());
    Expect("the usual seconds", Kills("seconds default").empty() && Kills("own-seconds default").empty() && !g_feed.seconds().usual && !g_feed.seconds().own);

    Kills("numbers on");
    Expect("numbers", *g_feed.change(byA).names[kKiller] == "#3 a" && !g_feed.change(byA).names[kHelper]);
    Kills("numbers only");
    Expect("only numbers", *g_feed.change(byA).names[kVictim] == "#4");
    Kills("numbers off");
}

static void Rules() {
    const Kill kill = MakeKill(3, 4, "knife_t", {kHeadshot, kSmoke}, 5);
    for (const char *yes : {"killer=#3", "killer=76561198000000001", "killer=key:1", "killer=watched", "killer=!#4", "killer=*", "killer=!none", "victim=#4", "helper=#5",
                            "weapon=knife_t", "weapon=knife*", "weapon=*IFE*", "weapon=!ak47", "headshot=yes", "smoke=yes", "wall=no", "noscope=no", "blind=no", "flash=no",
                            "dominated=no", "revenge=no", "wipe=no", "killer=#3 victim=#4 weapon=knife* headshot=yes"})
        Expect(yes, Fits(yes, kill));
    for (const char *no : {"killer=#4", "killer=!#3", "killer=none", "killer=!*", "killer=76561198000000009", "victim=#3", "helper=none", "weapon=knife", "weapon=!knife*",
                           "headshot=no", "wall=yes", "noscope=yes", "smoke=no", "blind=yes", "flash=yes", "dominated=yes", "revenge=yes", "wipe=yes", "killer=#3 weapon=ak47"})
        Expect(no, !Fits(no, kill));
    Expect("no helper", Fits("helper=none", MakeKill(3, 4, "awp")));

    const Change change = After("set-killer=#4 set-victim=key:1 set-helper=none killer-name=\"The One\" victim-name=\"\" helper-name=x set-weapon=awp "
                                "set-headshot=no set-wall=yes set-noscope=yes set-smoke=no set-blind=yes set-flash=yes set-dominated=yes set-revenge=yes set-wipe=yes "
                                "mark-killer=yes mark-victim=no mark-helper=yes seconds=12.5", kill);
    Expect("changes players", change.show && change.players[kKiller] == 4 && change.players[kVictim] == 3 && change.players[kHelper] == 0);
    Expect("changes names", change.names[kKiller] == "The One" && change.names[kVictim] == "" && change.names[kHelper] == "x");
    Expect("changes weapon and icons", change.weapon == "awp" && change.flags[kHeadshot] == false && change.flags[kWall] == true && change.flags[kNoscope] == true &&
           change.flags[kSmoke] == false && change.flags[kBlind] == true && change.flags[kFlash] == true && change.flags[kDominated] == true &&
           change.flags[kRevenge] == true && change.flags[kWipe] == true);
    Expect("changes marks and seconds", change.marks[kKiller] == true && change.marks[kVictim] == false && change.marks[kHelper] == true && change.seconds == 12.5);
    Expect("a player who is not there changes nothing", !After("set-killer=#9 show=yes", kill).players[kKiller]);
    Expect("leaves the rest", !After("set-weapon=awp", kill).flags[kHeadshot] && !After("set-weapon=awp", MakeKill(3, 4, "ak47")).names[kKiller]);

    Kills("rule clear");
    Kills("rule add weapon=knife* set-weapon=awp");
    Kills("rule add killer=#3 set-weapon=ak47 killer-name=x");
    Expect("the first rule that fits decides", g_feed.change(kill).weapon == "awp" && !g_feed.change(kill).names[kKiller] && g_feed.change(kill).rule == 1);
    Expect("others follow for other kills", g_feed.change(MakeKill(3, 4, "m4a1")).weapon == "ak47");
    Kills("rule edit 1 continue=yes");
    Expect("continue", g_feed.change(kill).weapon == "ak47" && g_feed.change(kill).names[kKiller] == "x" && g_feed.change(kill).rule == 2);
    Expect("edit keeps the rest", Kills("rule edit 1 -weapon show=no").empty() && !g_feed.change(MakeKill(4, 3, "m4a1")).show);
    Kills("rule list");
    Expect("list", g_printed == "1: set-weapon=awp continue=yes show=no\n2: killer=#3 set-weapon=ak47 killer-name=x\n");
    Kills("rule move 2 1"), Kills("rule list");
    Expect("move", !g_printed.rfind("1: killer=#3", 0));
    Kills("rule remove 1"), Kills("rule list");
    Expect("remove", !g_printed.rfind("1: set-weapon=awp", 0) && killfeed::Now().rules.size() == 1);

    for (auto [wrong, reason] : std::initializer_list<std::pair<const char *, const char *>>{
             {"rule add weapon=awp", "what to change"}, {"rule add wepon=awp show=no", "'wepon'"}, {"rule add show=maybe", "show must be yes or no"},
             {"rule add killer=me show=no", "killer must be a player"}, {"rule add set-killer=* show=no", "set-killer must be"}, {"rule add set-weapon=a/b", "set-weapon"},
             {"rule add seconds=0", "seconds must be"}, {"rule add show", "show needs a value"}, {"rule edit 1 -show -set-weapon", "what to change"},
             {"rule edit 2 show=no", "no rule"}, {"rule remove 0", "no rule"}, {"rule move 1 2", "no rule"}, {"rule remove x", "no rule"}}) {
        const std::string problem = Kills(wrong);
        Kills("rule list");
        Expect(wrong, Has(problem, reason) && g_printed == "1: set-weapon=awp continue=yes show=no\n");
    }
    Expect("an empty name can be typed and shown", Kills("rule add killer-name=\"\"").empty() && (Kills("rule list"), Has(g_printed, "2: killer-name=\"\"\n")));
    Kills("rule clear");
}

static void Fakes() {
    g_madeUp.clear();
    Expect("a made-up kill", Kills("fake killer=#3 victim=key:6 weapon=awp headshot=yes wipe=yes killer-name=\"A B\" mark-killer=yes seconds=2").empty() && g_madeUp.size() == 1);
    const Change &kill = g_madeUp[0];
    Expect("as it was given", kill.players[kKiller] == 3 && kill.players[kVictim] == 4 && !kill.players[kHelper] && kill.weapon == "awp" && kill.flags[kHeadshot] == true &&
           kill.flags[kWipe] == true && !kill.flags[kWall] && kill.names[kKiller] == "A B" && kill.marks[kKiller] == true && kill.seconds == 2);
    for (auto [wrong, reason] : std::initializer_list<std::pair<const char *, const char *>>{
             {"fake killer=#3 weapon=awp", "needs victim"}, {"fake victim=#3", "needs weapon"}, {"fake victim=none weapon=awp", "needs victim"}, {"fake victim=#9 weapon=awp", "afx_killfeed players"},
             {"fake victim=!#3 weapon=awp", "victim must be"}, {"fake victim=#3 weapon=a*", "weapon must be"}, {"fake victim=#3 weapon=awp show=no", "'show'"}})
        Expect(wrong, Has(Kills(wrong), reason) && g_madeUp.size() == 1);
}

static void LastKills() {
    g_demo.tick = 1000, g_feed.change(MakeKill(3, 4, "ak47", {kHeadshot}));
    g_demo.tick = 2000, g_feed.change(MakeKill(4, 3, "awp"));
    Expect("remembers kills", killfeed::Last().size() >= 2 && killfeed::Last().back().kill.weapon == "awp" && killfeed::Last().back().players[kKiller].name == "b");
    g_demo.tick = 1500, g_feed.change(MakeKill(5, 3, "m4a1"));
    Expect("forgets what comes again after a jump back", killfeed::Last().back().tick == 1500 && killfeed::Last()[killfeed::Last().size() - 2].tick <= 1000);
    for (int i = 0; i < 100; i++) g_feed.change(MakeKill(5, 3, "m4a1"));
    Expect("does not grow without end", killfeed::Last().size() <= 30);
    Kills("debug on"), Kills("rule add weapon=ak47 show=no");
    g_printed.clear(), g_feed.change(MakeKill(3, 4, "ak47", {kWall}, 5));
    Expect("debug", Has(g_printed, "kill at tick 1500: killer #3 a, victim #4 b, helper #5 bot, weapon ak47, wall, rule 1, hidden"));
    Kills("debug off"), Kills("rule clear");
}

static void Sounds() {
    const char *radio = "+player\\vo\\leet\\Radio_LetsGo02.wav", *legacy = "radio/legacy_whoo.wav", *winner = "+radio/ctwin.wav",
               *music = "*music/valve_csgo_01/wonround.mp3", *shot = "~weapons/ak47/ak47_01.wav", *awp = "~weapons\\AWP\\awp_01.wav", *place = "ambient/dust2/music_attribution_01.wav";
    Expect("radio", Mute("radio").empty() && !g_plays(radio) && !g_plays(legacy) && g_plays(winner) && g_plays(music) && g_plays(shot) && !g_voicesMuted);
    Expect("announcer and music", Mute("music announcer").empty() && g_plays(radio) && g_plays(legacy) && !g_plays(winner) && !g_plays(music) && g_plays(place));
    const std::string problem = Mute("radio steps");
    Expect("an unknown kind changes nothing", Has(problem, "steps") && Has(problem, "announcer") && mute::Now().kinds.size() == 2);
    Expect("voices", Mute("voice").empty() && g_voicesMuted && g_plays(radio));

    Expect("one weapon", Mute("add weapons/ak47/").empty() && !g_plays(shot) && g_plays(awp) && g_voicesMuted);
    Expect("any text", Mute("add weapons/*_01").empty() && !g_plays(awp) && g_plays("weapons/awp/zoom.wav"));
    Expect("kinds leave the names", Mute("radio").empty() && !g_plays(shot) && !g_plays(radio) && !g_voicesMuted);
    Expect("the same name once", Mute("add weapons/ak47/").empty() && mute::Now().names.size() == 2);
    Mute("list");
    Expect("list", g_printed == "afx_mute: radio\n1: weapons/ak47/\n2: weapons/*_01\n");
    Expect("remove by number", Mute("remove 2").empty() && g_plays(awp) && !g_plays(shot));
    Expect("remove by name", Mute("remove weapons/ak47/").empty() && g_plays(shot) && !g_plays(radio));
    for (const char *wrong : {"remove 1", "remove x", "add *", "add", "show", "show maybe"}) Expect(wrong, !Mute(wrong).empty());

    Mute("show on"), g_printed.clear();
    for (int i = 0; i < 3; i++) g_plays(shot), g_plays(radio);
    mute::OnTick();
    Expect("shows each name once", g_printed == "sound: weapons/ak47/ak47_01.wav\nsound: player/vo/leet/Radio_LetsGo02.wav (muted)\n");
    Mute("show off"), g_printed.clear();
    g_plays(awp), mute::OnTick();
    Expect("and only when asked", g_printed.empty());
    mute::Listen(true), g_plays(shot), g_plays(awp), g_plays(shot), mute::OnTick();
    Expect("heard sounds, the newest first", mute::Heard().size() == 2 && mute::Heard()[0].name == "weapons/AWP/awp_01.wav" && !mute::Heard()[0].muted);
    mute::Listen(false);
    Expect("everything again", Mute("none").empty() && !g_voicesMuted && g_plays(radio) && g_plays(music) && mute::Heard().empty());
}

int main() {
    Usual();
    Rules();
    Fakes();
    LastKills();
    Sounds();
    return g_failed != 0;
}
