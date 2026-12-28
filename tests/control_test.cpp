#include "../src/core/background.h"
#include "../src/core/camera.h"
#include "../src/core/console.h"
#include "../src/core/control.h"
#include "../src/core/engine.h"
#include "../src/core/hud.h"
#include "../src/core/killfeed.h"
#include "../src/core/effectdrawing.h"
#include "../src/core/layereffects.h"
#include "../src/core/layering.h"
#include "../src/core/text.h"
#include "../src/core/mute.h"
#include "../src/core/playback.h"
#include "../src/core/recorder.h"
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

static engine::Demo g_demo;
static campath::Path g_path;
static flight::Camera g_flight;
static pathfile::Views g_views;
static std::string g_map = "de_a";
static int g_flightVersion = 0, g_viewsVersion = 0;
static int g_version = 0;
static std::string g_done;
static bool g_idle = true;
static recorder::Result g_result;

namespace engine {
Demo GetDemo() { return g_demo; }
MatchClock GetMatchClock() { return {74697, 128}; }
uint64_t GetWatchedPlayer() { return 76561198000000001; }
std::vector<Player> GetPlayers() { return {{76561198000000001, "a b", 3, 1, 5}, {0, "bot", 4, 2, 6}}; }
bool Exec(const std::string &command) { return g_done += "exec " + command + ";", true; }
}
namespace hud {
const std::string &Choice() { static std::string choice = "full"; return choice; }
}
namespace killfeed {
const Choice &Now() {
    static Choice choice{76561198000000002, 76561198000000001, true, 2.5, 0, {{{"weapon", "knife*"}, {"killer-name", "a \\ b"}}, {{"show", "no"}}}};
    return choice;
}
const char *Numbers() { return "off"; }
static bool g_supported = false;
static std::deque<Seen> g_last;
bool Watch() { return g_supported; }
const std::deque<Seen> &Last() { return g_last; }
}
static layers::List g_layers;
static std::vector<std::string> g_folders;
static std::string g_savedAs;
namespace effectdrawing {
void UseFolders(const std::vector<std::string> &folders) { g_folders = folders; }
const std::vector<std::string> &Folders() { return g_folders; }
std::string ProblemOf(const presets::Choice &, const std::string &effect) { return effect == "Half@Add.fx" ? "OpenGL refuses it" : ""; }
}
namespace layereffects {
bool LoadFor(const layers::Layer &layer, effects::Loaded &loaded, std::string &error) { return effects::Load(layer.effects, g_folders, {}, loaded, error); }
bool Save(layers::Layer &layer, std::string path, bool mayReplace, std::string &) { return g_savedAs = layer.name + ">" + path + (mayReplace ? "!" : ""), layer.effects = {path, {}, {}}, true; }
}
namespace layering {
const layers::List &Now() { return g_layers; }
static bool g_kept = false;
bool Set(const layers::List &list, std::string &, From from) { return g_layers = list, g_kept = from == From::Before, true; }
const std::string &Shown() { static std::string shown = "none"; return shown; }
static bool g_waits = false;
static Picked g_picked;
bool WaitForClick(bool on, std::string &error) { return on && !g_demo.playing ? (error = "play a demo first.", false) : (g_waits = on, true); }
bool WaitsForClick() { return g_waits; }
const Picked &LastPicked() { return g_picked; }
}
namespace mute {
const Choice &Now() { static Choice choice{{"radio", "music"}, {"weapons/awp"}}; return choice; }
static bool g_listens = false;
static std::vector<Sound> g_heard = {{"weapons/ak47/ak47_01.wav", true}};
void Listen(bool on) { g_listens = on; }
const std::vector<Sound> &Heard() { return g_heard; }
}
namespace background {
bool Keep(Reason, bool on) { return g_done += on ? "keep;" : "", true; }
}
namespace console {
void Print(const char *, ...) {}
bool Run(const std::string &line, std::string &problem) {
    if (line.compare(0, 4, "afx_")) return false;
    if (line == "afx_bad") problem = "a \"bad\"\ncommand";
    g_done += line + ";";
    return true;
}
}
namespace playback {
void Open(const std::string &file) { g_done += "open " + file + ";"; }
void Jump(int tick, bool playOn) { g_done += "jump " + std::to_string(tick) + (playOn ? " on;" : " paused;"); }
bool Busy() { return false; }
}
namespace recorder {
bool Begin(const std::string &file, const Settings &s, bool, std::string &) {
    g_done += "record " + file + " " + std::to_string(s.fps * s.slow) + " " + formats::WriteNames(s.files.formats) + " " + std::to_string(s.files.crf) + ";";
    return g_idle = false, true;
}
void PlayDemoAtStart() {}
static looks::Variables g_variables;
const looks::Variables &VariablesNow() { return g_variables; }
static outputs::Sound g_sound = outputs::Sound::Video;
static shutter::Blur g_blur;
static formats::List g_own;
outputs::Sound SoundNow() { return g_sound; }
const shutter::Blur &BlurNow() { return g_blur; }
const formats::List &FormatsNow() { return g_own; }
std::string SetSound(outputs::Sound sound) { g_sound = sound; return ""; }
std::string SetBlur(const shutter::Blur &blur) { g_blur = blur; return ""; }
std::string SetFormats(const formats::List &own) { g_own = own; return own.size() > 1 ? "the layer hud uses the format small." : ""; }
std::string SetVariables(const looks::Variables &variables) { return g_variables = variables, ""; }
bool IsIdle() { return g_idle; }
bool IsRecording() { return !g_idle; }
double Seconds() { return 1.5; }
void Cancel() {}
void Stop() {
    g_result.ok = g_idle = true;
    g_result.file = "/video.mov";
    g_result.saved = {{"", "/video.mov", {}, ""}, {"hud", "/video hud.mov", {}, ""}};
}
const Result &Last() { return g_result; }
}
namespace camera {
const campath::Path &Path() { return g_path; }
int PathVersion() { return g_version; }
int PathDemo() { return 12800; }
const std::string &Map() { return g_map; }
void SetPath(campath::Path path) { g_path = path, g_version++; }
const flight::Camera &Flight() { return g_flight; }
int FlightVersion() { return g_flightVersion; }
std::string SetFlight(const std::vector<std::string> &settings) { return g_flightVersion++, g_flight.Set(settings[0], settings[1]); }
const pathfile::Views &Views() { return g_views; }
int ViewsVersion() { return g_viewsVersion; }
void SetViews(const std::string &map, pathfile::Views views) { g_map = map, g_views = views, g_viewsVersion++; }
std::string PlayPath() { return "a path needs at least two points."; }
void ShowPoint(size_t index) { g_done += "show " + std::to_string(index) + ";"; }
void StopPath() {}
Status GetStatus() { return {"off", {}, 400, {}}; }
}

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}

static std::string g_address;
static int Connect() {
    sockaddr_un name = {};
    name.sun_family = AF_UNIX;
    strcpy(name.sun_path, g_address.c_str());
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (connect(fd, reinterpret_cast<sockaddr *>(&name), sizeof name)) return close(fd), -1;
    fcntl(fd, F_SETFL, O_NONBLOCK);
    return fd;
}
static void Run(int milliseconds) {
    for (int i = 0; i < milliseconds; i += 6) control::OnTick(), usleep(6000);
}
static std::string Say(int fd, const std::string &text, int milliseconds = 60) {
    write(fd, text.data(), text.size());
    Run(milliseconds);
    std::string all;
    char data[65536];
    for (ssize_t n; (n = read(fd, data, sizeof data)) > 0;) all.append(data, size_t(n));
    return all;
}
static bool Has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }
static int Count(const std::string &text, const std::string &part) {
    int count = 0;
    for (size_t at = 0; (at = text.find(part, at)) != std::string::npos; at += part.size()) count++;
    return count;
}
static bool Closed(int fd) {
    char data[65536];
    ssize_t n;
    while ((n = read(fd, data, sizeof data)) > 0) {}
    return n == 0;
}

int main(int argc, char **argv) {
    if (argc > 1) return control::OnTick(), control::RecordKey() ? 1 : 0;
    unsetenv("AFX_CONTROL");
    Expect("without an address nothing is opened", !system((std::string(argv[0]) + " none").c_str()));

    char folder[] = "/tmp/fragfx-test-XXXXXX";
    mkdtemp(folder);
    g_address = std::string(folder) + "/game.socket";
    setenv("AFX_CONTROL", g_address.c_str(), 1);
    {
        sockaddr_un name = {};
        name.sun_family = AF_UNIX;
        strcpy(name.sun_path, g_address.c_str());
        int crashed = socket(AF_UNIX, SOCK_STREAM, 0);
        bind(crashed, reinterpret_cast<sockaddr *>(&name), sizeof name);
        close(crashed);
    }
    control::OnTick();
    struct stat st = {};
    lstat(g_address.c_str(), &st);
    Expect("takes the place of a socket that a crash left behind", S_ISSOCK(st.st_mode));
    Expect("only the user can open it", (st.st_mode & 0777) == 0600);
    Expect("the record key is not for us while nobody is connected", !control::RecordKey());

    g_demo.playing = g_demo.inGame = true;
    g_demo.tick = 77, g_demo.totalTicks = 1000;
    int a = Connect(), b = Connect();
    std::string first = Say(a, ""), second = Say(b, "");
    Expect("says its version first", !first.compare(0, 9, "{\"hello\":") && Has(second, "hello"));
    Expect("tells the state", Has(first, "\"tick\":77,\"total\":1000") && Has(first, "\"watched\":\"76561198000000001\""));
    Expect("tells what is seen and heard", Has(first, "\"kills\":\"76561198000000002\",\"keep\":true,\"muted\":[\"radio\",\"music\"],\"mutedNames\":[\"weapons/awp\"]"));
    Expect("tells the time of the match and what is drawn", Has(first, "\"start\":74697,\"rate\":128.0000,\"drawing\":{\"on\":false,\"axes\":false,\"cameras\":true,\"numbers\":24.0000}"));
    Expect("tells the rules", Has(first, "\"mark\":\"76561198000000001\",\"killSeconds\":2.5000,\"ownKillSeconds\":0.0000,"
                                         "\"rules\":[[[\"weapon\",\"knife*\"],[\"killer-name\",\"a \\\\ b\"]],[[\"show\",\"no\"]]],\"numbers\":\"off\""));
    Expect("does not repeat a state that did not change", Count(Say(a, "", 200), "{\"state\"") <= 1);
    Expect("shows that it is alive", Has(Say(a, "", 1100), "state"));

    Expect("keeps the game running behind other windows", g_done == "keep;");
    g_done.clear();
    Say(a, "12 afx_h");
    Expect("waits for the end of a line", g_done.empty());
    std::string answer = Say(a, "ud none\n13 afx_bad\n14 demo_pause\n");
    Expect("runs commands in order", g_done == "afx_hud none;afx_bad;exec demo_pause;");
    Expect("answers our commands", Has(answer, "{\"answer\":12,\"problem\":null}") &&
                                       Has(answer, "{\"answer\":13,\"problem\":\"a \\\"bad\\\"\\u000acommand\"}") && !Has(answer, "14"));
    g_done.clear();
    Say(a, "1 @open /a b/c.dem\n2 @jump 500 1\n3 @jump 600 0\n4 @show 2\nnonsense\n5 @what\n");
    Expect("opens, jumps and shows points", g_done == "open /a b/c.dem;jump 500 on;jump 600 paused;show 1;");

    killfeed::g_last.push_back({7, 1234, {{3, 76561198000000001, "a \"b\""}, {4, 0, "bot"}, {}}, {{3, 4, 0}, "ak47", {true}}, false, 2});
    Expect("kills and sounds are not told without being asked", !Has(Say(a, "", 100), "\"kills\":[") && !Has(Say(b, ""), "\"sounds\":[") && !mute::g_listens);
    Expect("says that another game version has no kills", Has(Say(a, "18 @watch 1 0\n"), "\"answer\":18,\"problem\":\"the kill feed"));
    killfeed::g_supported = true;
    const std::string watched = Say(a, "19 @watch 1 1\n", 200);
    Expect("tells the last kills", Has(watched, "{\"kills\":[{\"id\":7,\"tick\":1234,\"killer\":{\"number\":3,\"player\":\"76561198000000001\",\"name\":\"a \\\"b\\\"\"},"
                                                "\"victim\":{\"number\":4,\"player\":\"0\",\"name\":\"bot\"},\"helper\":null,\"weapon\":\"ak47\",\"icons\":[\"headshot\"],\"shown\":false,\"rule\":2}]}"));
    Expect("tells the last sounds", Has(watched, "{\"sounds\":[{\"name\":\"weapons/ak47/ak47_01.wav\",\"muted\":true}]}") && mute::g_listens);
    Expect("only to the one who asked, and once", !Has(Say(b, ""), "\"sounds\":[") && !Has(Say(a, "", 100), "\"sounds\":["));
    mute::g_heard[0].muted = false;
    Expect("and again when they change", Has(Say(a, ""), "\"muted\":false}]"));
    Say(a, "20 @watch 1 0\n");
    Expect("until nobody listens", !mute::g_listens);

    Say(b, "");
    std::string own = Say(a, "21 @path { \"points\": [ { \"tick\": 5, \"position\": [0.1, 2, 3], \"angles\": [0, 0, 0], \"fov\": 90 } ] }\n");
    Expect("sets a path with one point", g_path.points.size() == 1 && Has(own, "\"position\": [0.1, 2, 3]") && Has(own, "\"from\":21,\"demo\":12800}"));
    Expect("tells everybody else too", Has(Say(b, ""), "\"from\":0,\"demo\":12800}"));
    Expect("refuses a damaged path", Has(Say(a, "22 @path {\n"), "\"answer\":22,\"problem\":\"not valid JSON\"") && g_path.points.size() == 1);
    own = Say(a, "23 @path {\"points\": [{\"tick\": 5.5, \"position\": [0, 0, 0], \"angles\": [0, 0, 0], \"fov\": 90, \"selected\": true}], \"hold\": false, \"smooth\": {\"fov\": \"line\"}}\n");
    Expect("keeps the settings of a path", g_path.points[0].tick == 5.5 && !g_path.hold && g_path.straight[campath::kFov] && Has(own, "\"selected\": true") &&
                                               Has(own, "\"smooth\": { \"fov\": \"line\" }, \"hold\": false"));
    own = Say(a, "24 @flight smooth on\n25 @flight smooth maybe\n26 @views de_b {\"views\": {\"A \\\"site\": 1}}\n"
                 "27 @views de_b {\"views\": {\"A site\": {\"position\": [1, 2, 3], \"angles\": [0, 0, 0], \"fov\": 90}}}\n");
    Expect("sets how the camera flies", Has(own, "{\"flight\":[{\"name\":\"smooth\",\"value\":\"on\",\"usual\":false,\"choices\":[\"off\",\"on\"]},"
                                                 "{\"name\":\"smooth-move\",\"value\":\"0.5\",\"usual\":true,\"least\":0.0000,\"most\":10.0000}") &&
                                            Has(own, "\"answer\":25,\"problem\":\"smooth must be"));
    Expect("sets the stored views", g_views.size() == 1 && g_map == "de_b" && Has(own, ", \"map\": \"de_b\"}") && Has(own, "{ \"views\": {   \"A site\": { \"position\": [1, 2, 3]") && Has(own, "\"answer\":26,\"problem\":\""));
    Expect("tells everybody once", Has(Say(b, ""), "\"flight\":[") && !Has(Say(b, "", 100), "\"flight\":["));
    own = Say(a, "28 @layers world|depth name=\"far away\" far=5000 as=exr|hud\n");
    Expect("sets and tells the layers", g_layers.size() == 3 && Has(own, "\"layers\":[{\"kind\":\"world\"},{\"kind\":\"depth\",\"name\":\"far away\",\"far\":\"5000\",\"as\":\"exr\"},{\"kind\":\"hud\"}],"
                                                                  "\"shownLayer\":\"none\",\"drawings\":4"));
    own = Say(a, "28 @layers clean blur=on [part=map color=#000000] [player=watched opacity=0.5]\n");
    Expect("sets and tells rules", Has(own, "\"blur\":\"on\",\"rules\":[{\"part\":\"map\",\"color\":\"#000000\"},{\"player\":\"watched\",\"opacity\":\"0.5\"}]}]"));
    Expect("sets the layers again", Has(Say(a, "28 @layers world|depth|hud\n"), "\"kind\":\"hud\"") && g_layers.size() == 3);
    Say(a, "28 @kept-layers world|depth|hud\n");
    Expect("knows layers from the last start", layering::g_kept && g_layers.size() == 3);
    Expect("refuses wrong layers", Has(Say(a, "29 @layers world|smoke\n"), "\"answer\":29,\"problem\":\"unknown kind of layer 'smoke'") && g_layers.size() == 3);
    Expect("removes all layers", Has(Say(a, "29 @layers\n"), "\"layers\":[],\"shownLayer\":\"none\",\"drawings\":1") && g_layers.empty());
    const std::string samples = std::filesystem::absolute("tests/effects").string();
    own = Say(a, "29 @effect-folders /a b|/c\n");
    Expect("sets and tells the folders with effects", g_folders.size() == 2 && Has(own, "{\"effects\":{\"folders\":[\"/a b\",\"/c\"],\"layers\":[]}}"));
    own = Say(a, "29 @layers clean name=\"my film\" effects=\"" + samples + "/film.ini\" change=\"Add.fx Amount 0.5\"\n");
    Expect("tells the preset and its changes", Has(own, "\"name\":\"my film\",\"effects\":\"" + samples + "/film.ini\",\"effect_changes\":[\"Add.fx Amount 0.5\"]}]"));
    Expect("tells the effects", Has(own, "\"layers\":[{\"layer\":\"my film\",\"problem\":null,\"effects\":[{\"id\":\"Half@Add.fx\",\"name\":\"Half\",\"label\":\"\",\"file\":\"Add.fx\",\"on\":true,\"problem\":\"OpenGL refuses it\"}") &&
                                       Has(own, "{\"id\":\"Add@Add.fx\",\"name\":\"Add\",\"label\":\"Add light\",\"file\":\"Add.fx\",\"on\":true,\"problem\":null}]"));
    Expect("tells the settings", Has(own, "\"files\":[{\"name\":\"Add.fx\",\"settings\":[{\"name\":\"Amount\",\"label\":\"How much\",\"help\":\"Adds light\",\"category\":\"\",\"type\":\"fraction\",\"value\":[0.5],\"usual\":[0.2],"
                                          "\"limits\":[0,1],\"step\":0.01,\"choices\":[],\"color\":false}"));
    Expect("tells the effects once", !Has(Say(a, "", 100), "\"effects\":{"));
    own = Say(a, "29 @save-effects \"my film\" \"/x/new one.ini\"\n30 @save-effects hud /x\n");
    Expect("saves a preset", g_savedAs == "my film>/x/new one.ini!" && Has(own, "\"answer\":29,\"problem\":null") && Has(own, "\"answer\":30,\"problem\":\"this layer has no preset.\""));
    Expect("tells a preset that is gone", Has(own, "\"layer\":\"my film\",\"problem\":\"") && Has(own, "\"effects\":[],\"files\":[]"));
    Say(a, "29 @layers\n");
    Expect("bytes that are no text", text::Readable("a\xffo\xcc\x88\xc3") == "a?o\xcc\x88?");
    own = Say(a, "29 @variables r_drawdecals=0,fog_enable=1\n30 @variables sv_cheats=1\n");
    Expect("sets and tells the variables of recordings", Has(own, "\"variables\":\"r_drawdecals=0,fog_enable=1\"") && Has(own, "\"answer\":30,\"problem\":\"'sv_cheats' is not"));
    Expect("waits for a click", Has(Say(a, "31 @pick 1\n"), "\"picking\":true") && Has(Say(a, "32 @pick 0\n"), "\"picking\":false"));
    Say(a, "33 @pick 1\n");
    Expect("goes on waiting while the app is there", layering::g_waits);
    layering::g_picked = {1, {{materials::Part::Players, "models/a", "Model textures", "Character", "a.mdl", 5}, {materials::Part::Map, "wall", "World textures", "LightmappedGeneric", "", 0}}};
    Expect("tells what was picked, once", Has(Say(a, ""), "{\"picked\":[{\"part\":\"players\",\"material\":\"models/a\",\"group\":\"Model textures\",\"shader\":\"Character\",\"model\":\"a.mdl\","
                                                          "\"player\":\"76561198000000001\",\"name\":\"a b\"},{\"part\":\"map\"") && !Has(Say(a, "", 100), "picked"));
    Expect("tells about the record key", control::RecordKey() && Has(Say(a, ""), "{\"key\":\"record\"}"));

    own = Say(a, "34 @outputs both|8 90 10|small mp4 -vcodec libx264 -crf 26\n");
    Expect("sets and tells formats, blur and sound", Has(own, "\"answer\":34,\"problem\":null") && Has(own, "\"outputs\":{\"own\":[{\"name\":\"small\",\"ending\":\"mp4\",\"options\":\"-c:v libx264 -crf 26\"}],\"blur\":{\"samples\":8,") &&
                                                         Has(own, "\"sound\":\"both\"") && recorder::g_blur.degrees == 90 && recorder::g_blur.trail == 10);
    own = Say(a, "35 @outputs off|off|small mp4 -c:v libx264 -passlogfile x\n36 @outputs loud|off\n37 @outputs off|1 180 0\n38 @outputs off|off|a mp4 -c:v ffv1|b mp4 -c:v libx264\n");
    Expect("refuses harmful formats and changes nothing", Has(own, "-passlogfile") && Has(own, "must be one of: video, file, both, off") && Has(own, "from 2 to 64") && recorder::g_sound == outputs::Sound::Both && recorder::g_blur.samples == 8);
    Expect("goes back to the usual files", Has(Say(a, "39 @outputs video|off\n"), "\"outputs\":{\"own\":[],\"blur\":null,\"sound\":\"video\"}"));

    while (!Say(b, "").empty()) {}
    g_done.clear();
    Say(a, "30 @record 60 5 h264,png 20 /my videos/x.mp4\n");
    Expect("records", g_done == "record /my videos/x.mp4 300 h264,png 20;" && !g_idle);
    close(a);
    Run(60);
    Expect("ends the recording of somebody who left", g_idle && Has(Say(b, ""), "{\"recorded\":{\"seconds\":0.0000,\"problem\":null,\"files\":[\"/video.mov\",\"/video hud.mov\"]}}"));

    int silent = Connect();
    int small = 1024;
    setsockopt(silent, SOL_SOCKET, SO_RCVBUF, &small, sizeof small);
    for (int i = 0; i < 40000; i++) g_path.points.push_back(g_path.points[0]);
    g_version++;
    Run(5600);
    Expect("drops somebody who does not read", Closed(silent));

    control::OnExit();
    Expect("leaves nothing behind", lstat(g_address.c_str(), &st) && errno == ENOENT);
    rmdir(folder);
    return g_failed != 0;
}
