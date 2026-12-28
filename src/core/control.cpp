#include "control.h"
#include "../platform/connection.h"
#include "background.h"
#include "camera.h"
#include "console.h"
#include "effectdrawing.h"
#include "engine.h"
#include "hud.h"
#include "killfeed.h"
#include "layereffects.h"
#include "layering.h"
#include "mute.h"
#include "playback.h"
#include "recorder.h"
#include "text.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kPause = std::chrono::milliseconds(5);
constexpr auto kStatePause = std::chrono::milliseconds(33);
constexpr auto kStatePauseInRecording = std::chrono::milliseconds(200);
constexpr auto kHeartbeat = std::chrono::milliseconds(1000);
constexpr auto kEffectsPause = std::chrono::milliseconds(1000);
constexpr auto kPatience = std::chrono::seconds(5);
constexpr size_t kLongestLine = 4 << 20;

struct Client {
    int connection;
    std::string in, out;
    Clock::time_point moved = Clock::now();
    std::string state;
    Clock::time_point stateSent;
    int pathVersion = -1, flightVersion = -1, viewsVersion = -1, picked = layering::LastPicked().id;
    long pathFrom = 0;
    bool wantsKills = false, wantsSounds = false;
    std::string kills, sounds, effects;
    bool over = false;
};

std::string g_address;
int g_listener = platform::kNone;
std::vector<Client> g_clients;
int g_recordingFor = platform::kNone;
bool g_wasRecording = false;

std::string Quote(const std::string &text) {
    std::string out = "\"";
    for (unsigned char c : text) {
        char code[8];
        if (c == '"' || c == '\\') out += '\\', out += char(c);
        else if (c < 0x20) snprintf(code, sizeof code, "\\u%04x", c), out += code;
        else out += char(c);
    }
    return out + '"';
}

const char *YesNo(bool yes) { return yes ? "true" : "false"; }

std::string Number(double value) {
    char text[32];
    snprintf(text, sizeof text, "%.4f", std::isfinite(value) ? value : 0);
    std::replace(text, text + strlen(text), ',', '.');
    return text;
}
std::string Numbers(const double *v) { return "[" + Number(v[0]) + "," + Number(v[1]) + "," + Number(v[2]) + "]"; }

std::string WriteOptions(const killrules::Options &options) {
    std::string all;
    for (const auto &[name, value] : options) all += (all.empty() ? "[" : ",[") + Quote(name) + "," + Quote(value) + "]";
    return "[" + all + "]";
}

template <typename List, typename F> std::string JoinWith(const List &list, F write) {
    std::string all;
    for (const auto &entry : list) all += (all.empty() ? "" : ",") + write(entry);
    return all;
}
template <typename List, typename F> std::string Join(const List &list, F write) { return "[" + JoinWith(list, write) + "]"; }

std::string WriteMembers(const std::vector<std::pair<std::string, std::string>> &values) {
    return JoinWith(values, [](const auto &value) { return Quote(value.first) + ":" + Quote(value.second); });
}

std::string WriteLayer(const layers::Layer &layer) {
    const std::string settings = WriteMembers(layers::Parts(layer));
    std::string lists;
    if (!layer.effects.folders.empty()) lists += ",\"effect_folders\":" + Join(layer.effects.folders, Quote);
    if (!layer.effects.changes.empty()) lists += ",\"effect_changes\":" + Join(layer.effects.changes, [](const presets::Change &change) { return Quote(presets::Write(change)); });
    if (!layer.look.rules.empty()) lists += ",\"rules\":" + Join(layer.look.rules, [](const looks::Rule &rule) { return "{" + WriteMembers(looks::Options(rule)) + "}"; });
    return "{" + settings + lists + "}";
}

std::string Words(const std::string &text) { return Quote(text::Readable(text)); }
std::string Value(double value) { return std::isfinite(value) ? looks::WriteNumber(value) : "0"; }
std::string Values(const std::vector<double> &values) { return Join(values, Value); }
std::string OrNull(const std::string &text) { return text.empty() ? "null" : Words(text); }

std::string WriteSetting(const effects::Setting &setting) {
    constexpr const char *kTypes[] = {"switch", "whole", "fraction"};
    return "{\"name\":" + Words(setting.name) + ",\"label\":" + Words(setting.label) + ",\"help\":" + Words(setting.help) + ",\"category\":" + Words(setting.category) +
           ",\"type\":\"" + kTypes[int(setting.type)] + "\",\"value\":" + Values(setting.value) + ",\"usual\":" + Values(setting.usual) + ",\"limits\":" +
           (setting.HasLimits() ? Values({setting.least, setting.most}) : "null") + ",\"step\":" + Value(setting.step) +
           ",\"choices\":" + Join(setting.choices, Words) + ",\"color\":" + YesNo(setting.isColor) + "}";
}

std::string WriteEffects(const layers::Layer &layer) {
    effects::Loaded loaded;
    std::string error;
    layereffects::LoadFor(layer, loaded, error);
    return "{\"layer\":" + Quote(layer.name) + ",\"problem\":" + OrNull(error) + ",\"effects\":" + Join(loaded.effects, [&](const effects::Effect &effect) {
        const std::string problem = effect.problem.empty() ? effectdrawing::ProblemOf(layer.effects, effect.Id()) : effect.problem;
        return "{\"id\":" + Words(effect.Id()) + ",\"name\":" + Words(effect.name) + ",\"label\":" + Words(effect.label) + ",\"file\":" + Words(effect.file) +
               ",\"on\":" + YesNo(effect.on) + ",\"problem\":" + (effect.on ? OrNull(problem) : "null") + "}";
    }) + ",\"files\":" + Join(loaded.files, [](const effects::File &file) {
        return "{\"name\":" + Words(file.name) + ",\"settings\":" + Join(file.settings, WriteSetting) + "}";
    }) + "}";
}

const std::string &EffectsMessage() {
    static std::string known, message;
    static Clock::time_point when;
    layers::List with;
    std::string now;
    for (const layers::Layer &layer : layering::Now())
        if (!layer.effects.IsOff()) with.push_back(layer), now += layers::Write(layer) + "|";
    for (const std::string &folder : effectdrawing::Folders()) now += folder + "|";
    const bool looksAgain = !with.empty() && recorder::IsIdle() && Clock::now() - when > kEffectsPause;
    if (!message.empty() && now == known && !looksAgain) return message;
    known = now, when = Clock::now();
    return message = "{\"effects\":{\"folders\":" + Join(effectdrawing::Folders(), Quote) + ",\"layers\":" + Join(with, WriteEffects) + "}}";
}

std::string WriteOutputs() {
    const shutter::Blur &blur = recorder::BlurNow();
    const std::string blurred = blur.IsOff() ? "null" : "{\"samples\":" + std::to_string(blur.samples) + ",\"shutter\":" + Number(blur.degrees) + ",\"trail\":" + Number(blur.trail) + "}";
    const std::string own = Join(recorder::FormatsNow(), [](const formats::Format &format) {
        return "{\"name\":" + Quote(format.name) + ",\"ending\":" + Quote(format.ending) + ",\"options\":" + Quote(formats::Write(format.options)) + "}";
    });
    return "{\"own\":" + own + ",\"blur\":" + blurred + ",\"sound\":" + Quote(outputs::SoundNames()[size_t(recorder::SoundNow())]) + "}";
}

std::string SetOutputs(const std::string &line) {
    std::vector<std::string> parts;
    std::istringstream in(line);
    for (std::string part; std::getline(in, part, '|');) parts.push_back(part);
    outputs::Sound sound = outputs::Sound::Video;
    if (parts.size() < 2 || !outputs::ReadSound(parts[0], sound)) return "the sound must be one of: " + formats::Join(outputs::SoundNames()) + ".";
    std::string error;
    shutter::Blur blur;
    if (parts[1] != "off") {
        std::istringstream numbers(parts[1]);
        if (!(numbers >> blur.samples >> blur.degrees >> blur.trail)) return "motion blur needs three numbers.";
        if (!shutter::Check(blur, error)) return error + ".";
    }
    formats::List own;
    for (size_t i = 2; i < parts.size(); i++)
        if (!formats::Read(own, parts[i], error)) return error + ".";
    if (const std::string problem = recorder::SetFormats(own); !problem.empty()) return problem;
    recorder::SetBlur(blur);
    return recorder::SetSound(sound);
}

std::string State() {
    const engine::Demo demo = engine::GetDemo();
    const camera::Status cam = camera::GetStatus();
    const killfeed::Choice &kills = killfeed::Now();
    const engine::MatchClock match = engine::GetMatchClock();
    const std::string drawing = std::string("{\"on\":") + YesNo(cam.drawing.on) + ",\"axes\":" + YesNo(cam.drawing.axes) + ",\"cameras\":" +
                                YesNo(cam.drawing.cameras) + ",\"numbers\":" + Number(cam.drawing.numbers) + "}";
    const char *recording = recorder::IsRecording() ? "on" : recorder::IsIdle() ? "off" : "busy";
    return std::string("{\"state\":{\"playing\":") + YesNo(demo.playing && demo.inGame) + ",\"tick\":" + std::to_string(demo.tick) +
           ",\"total\":" + std::to_string(demo.totalTicks) + ",\"paused\":" + YesNo(demo.paused) +
           ",\"moving\":" + YesNo(playback::Busy()) + ",\"camera\":\"" + cam.mode + "\",\"position\":" + Numbers(cam.view.position) +
           ",\"angles\":" + Numbers(cam.view.angles) + ",\"fov\":" + Number(cam.view.fov) + ",\"speed\":" + Number(cam.speed) + ",\"start\":" + std::to_string(match.start) + ",\"rate\":" + Number(match.rate) + ",\"drawing\":" + drawing +
           ",\"watched\":\"" + std::to_string(engine::GetWatchedPlayer()) + "\",\"hud\":\"" + hud::Choice() +
           "\",\"kills\":\"" + std::to_string(kills.player) + "\",\"keep\":" + YesNo(kills.keep) +
           ",\"muted\":" + Join(mute::Now().kinds, Quote) + ",\"mutedNames\":" + Join(mute::Now().names, Quote) +
           ",\"mark\":\"" + std::to_string(kills.mark) + "\",\"killSeconds\":" + Number(kills.seconds) + ",\"ownKillSeconds\":" +
           Number(kills.ownSeconds) + ",\"rules\":" + Join(kills.rules, WriteOptions) + ",\"numbers\":\"" + killfeed::Numbers() +
           "\",\"layers\":" + Join(layering::Now(), WriteLayer) + ",\"shownLayer\":" + Quote(layering::Shown()) + ",\"drawings\":" +
           std::to_string(layers::Drawings(layering::Now())) + ",\"recording\":\"" + recording + "\",\"seconds\":" + Number(recorder::IsIdle() ? 0 : recorder::Seconds()) +
           ",\"outputs\":" + WriteOutputs() + ",\"variables\":" + Quote(looks::Write(recorder::VariablesNow())) + ",\"picking\":" + YesNo(layering::WaitsForClick()) + "}}";
}

std::string KillsMessage() {
    return "{\"kills\":" + Join(killfeed::Last(), [](const killfeed::Seen &seen) {
        std::string kill = "{\"id\":" + std::to_string(seen.id) + ",\"tick\":" + std::to_string(seen.tick);
        for (int r = 0; r < killrules::kRoles; r++) {
            const auto &p = seen.players[r];
            kill += std::string(",\"") + killrules::kRoleNames[r] + "\":" +
                    (p.number ? "{\"number\":" + std::to_string(p.number) + ",\"player\":\"" + std::to_string(p.steamId) + "\",\"name\":" + Quote(p.name) + "}" : "null");
        }
        std::vector<std::string> flags;
        for (int f = 0; f < killrules::kFlags; f++)
            if (seen.kill.flags[f]) flags.push_back(killrules::kFlagNames[f]);
        return kill + ",\"weapon\":" + Quote(seen.kill.weapon) + ",\"icons\":" + Join(flags, Quote) + ",\"shown\":" + YesNo(seen.shown) +
               ",\"rule\":" + std::to_string(seen.rule) + "}";
    }) + "}";
}

std::string PickedMessage() {
    const std::vector<engine::Player> players = engine::GetPlayers();
    return "{\"picked\":" + Join(layering::LastPicked().hits, [&](const passes::Hit &hit) {
        std::string text = "{\"part\":" + Quote(materials::PartNames()[size_t(hit.part)]) + ",\"material\":" + Quote(hit.material) + ",\"group\":" + Quote(hit.group) +
                           ",\"shader\":" + Quote(hit.shader) + ",\"model\":" + Quote(hit.model);
        for (const engine::Player &player : players)
            if (player.place == hit.player) text += ",\"player\":\"" + (player.steamId ? std::to_string(player.steamId) : "#" + std::to_string(player.userId)) + "\",\"name\":" + Quote(player.name);
        return text + "}";
    }) + "}";
}

std::string SoundsMessage() {
    return "{\"sounds\":" + Join(mute::Heard(), [](const mute::Sound &sound) {
        return "{\"name\":" + Quote(sound.name) + ",\"muted\":" + YesNo(sound.muted) + "}";
    }) + "}";
}

std::string OneLine(std::string json) {
    std::replace(json.begin(), json.end(), '\n', ' ');
    return json;
}

std::string PathMessage(const Client &c) {
    return "{\"path\":" + OneLine(pathfile::ToJson(camera::Path())) + ",\"from\":" + std::to_string(c.pathFrom) +
           ",\"demo\":" + std::to_string(camera::PathDemo()) + "}";
}

std::string ViewsMessage() {
    std::string json = OneLine(pathfile::ToJson(camera::Views()));
    return json.insert(json.rfind('}'), ", \"map\": " + Quote(camera::Map()));
}

std::string FlightMessage() {
    std::string all;
    for (int i = 0; i < flight::kSettings; i++) {
        const flight::Setting &s = flight::kTable[i];
        const std::string limits = s.choices[0] ? "\"choices\":[" + Quote(s.choices[0]) + "," + Quote(s.choices[1]) + "]"
                                                : "\"least\":" + Number(s.least) + ",\"most\":" + Number(s.most);
        all += std::string(i ? "," : "") + "{\"name\":" + Quote(s.name) + ",\"value\":" + Quote(camera::Flight().Value(i)) +
               ",\"usual\":" + YesNo(camera::Flight().IsUsual(i)) + "," + limits + "}";
    }
    return "{\"flight\":[" + all + "]}";
}

void Tell(Client &c, const std::string &message) { c.out += message + "\n"; }
void TellAll(const std::string &message) {
    for (Client &c : g_clients) Tell(c, message);
}

std::string Special(Client &c, long number, const std::string &line) {
    std::istringstream words(line);
    std::string verb, error;
    words >> verb;
    auto rest = [&] {
        std::string text;
        std::getline(words >> std::ws, text);
        return text;
    };
    if (verb == "@open") {
        std::string file = rest();
        if (file.empty() || file.find('"') != std::string::npos) return "this file name cannot be opened.";
        camera::SetPath({});
        playback::Open(file);
    } else if (verb == "@jump") {
        int tick = 0, playOn = 0;
        if (!(words >> tick >> playOn) || tick < 0) return "not a place in the demo.";
        playback::Jump(tick, playOn);
    } else if (verb == "@path") {
        campath::Path path;
        if (!pathfile::FromJson(rest(), path, error, 0)) return error;
        camera::SetPath(std::move(path));
        c.pathVersion = -1;
        c.pathFrom = number;
    } else if (verb == "@show") {
        size_t point = 0;
        words >> point;
        camera::ShowPoint(point - 1);
    } else if (verb == "@play") {
        return camera::PlayPath();
    } else if (verb == "@stop") {
        camera::StopPath();
    } else if (verb == "@flight") {
        return camera::SetFlight(text::Words(rest()));
    } else if (verb == "@views") {
        std::string map;
        pathfile::Views views;
        words >> map;
        if (!pathfile::FromJson(rest(), views, error)) return error;
        camera::SetViews(map, std::move(views));
    } else if (verb == "@layers" || verb == "@kept-layers") {
        layers::List list;
        std::istringstream lines(rest());
        for (std::string layer; std::getline(lines, layer, '|');)
            if (!layers::Read(list, layer, error)) return error + ".";
        layering::Set(list, error, verb == "@layers" ? layering::From::User : layering::From::Before);
        return error;
    } else if (verb == "@outputs") {
        return SetOutputs(rest());
    } else if (verb == "@effect-folders") {
        std::vector<std::string> folders;
        std::istringstream all(rest());
        for (std::string folder; std::getline(all, folder, '|');)
            if (presets::IsPath(folder) && folders.size() < presets::kMostFolders) folders.push_back(folder);
        effectdrawing::UseFolders(folders);
    } else if (verb == "@save-effects") {
        const std::vector<std::string> names = text::Words(rest());
        layers::List list = layering::Now();
        const layers::Layer *layer = names.size() == 2 ? layers::Find(list, names[0]) : nullptr;
        if (!layer || layer->effects.IsOff()) return "this layer has no preset.";
        if (!layereffects::Save(const_cast<layers::Layer &>(*layer), names[1], true, error)) return error + ".";
        layering::Set(list, error);
        return error;
    } else if (verb == "@pick") {
        int on = 0;
        words >> on;
        layering::WaitForClick(on, error);
        return error;
    } else if (verb == "@variables") {
        looks::Variables variables;
        if (!looks::ReadVariables(rest(), variables, error)) return error + ".";
        return recorder::SetVariables(variables);
    } else if (verb == "@watch") {
        int kills = 0, sounds = 0;
        words >> kills >> sounds;
        if (kills && !killfeed::Watch()) return "the kill feed cannot be changed in this game version.";
        c.wantsKills = kills, c.wantsSounds = sounds;
        c.kills.clear(), c.sounds.clear();
    } else if (verb == "@record") {
        recorder::Settings settings;
        std::string names;
        words >> settings.fps >> settings.slow >> names >> settings.files.crf;
        if (!formats::ReadNames(names, settings.files.formats, error)) return error + ".";
        const engine::Demo demo = engine::GetDemo();
        if (!demo.playing || !demo.inGame) return "play a demo first.";
        settings.blur = recorder::BlurNow(), settings.sound = recorder::SoundNow();
        if (!recorder::Begin(rest(), settings, false, error)) return error;
        recorder::PlayDemoAtStart();
        g_recordingFor = c.connection;
    } else {
        return "unknown command " + verb + ".";
    }
    return "";
}

void Do(Client &c, const std::string &line) {
    char *end = nullptr;
    const long number = strtol(line.c_str(), &end, 10);
    if (end == line.c_str() || *end != ' ') return;
    const std::string command = end + 1;
    std::string problem;
    if (command[0] == '@') problem = Special(c, number, command);
    else if (!console::Run(command, problem)) return void(engine::Exec(command));
    Tell(c, "{\"answer\":" + std::to_string(number) + ",\"problem\":" + (problem.empty() ? "null" : Quote(problem)) + "}");
}

void Read(Client &c) {
    char data[16384];
    long size;
    while ((size = platform::Receive(c.connection, data, sizeof data)) > 0) c.in.append(data, size_t(size));
    size_t from = 0;
    for (size_t end; (end = c.in.find('\n', from)) != std::string::npos; from = end + 1) Do(c, c.in.substr(from, end - from));
    c.in.erase(0, from);
    if (size < 0 || c.in.size() > kLongestLine) c.over = true;
}

void Report(Client &c, Clock::time_point now, const std::string &state) {
    if (c.pathVersion != camera::PathVersion()) {
        const bool own = c.pathVersion == -1 && c.pathFrom;
        if (!own) c.pathFrom = 0;
        Tell(c, PathMessage(c));
        c.pathVersion = camera::PathVersion();
        c.pathFrom = 0;
    }
    if (std::exchange(c.flightVersion, camera::FlightVersion()) != camera::FlightVersion()) Tell(c, FlightMessage());
    if (std::exchange(c.viewsVersion, camera::ViewsVersion()) != camera::ViewsVersion())
        Tell(c, ViewsMessage());
    if (std::exchange(c.picked, layering::LastPicked().id) != layering::LastPicked().id) Tell(c, PickedMessage());
    if (c.out.empty() && !c.state.empty())
        if (const std::string &effects = EffectsMessage(); effects != c.effects) Tell(c, c.effects = effects);
    if (c.out.empty() && c.wantsKills)
        if (std::string kills = KillsMessage(); kills != c.kills) Tell(c, c.kills = kills);
    if (c.out.empty() && c.wantsSounds)
        if (std::string sounds = SoundsMessage(); sounds != c.sounds) Tell(c, c.sounds = sounds);
    if (!c.out.empty() || (state == c.state && now - c.stateSent < kHeartbeat)) return;
    Tell(c, state);
    c.state = state;
    c.stateSent = now;
}

void Write(Client &c, Clock::time_point now) {
    while (!c.out.empty()) {
        long size = platform::Send(c.connection, c.out.data(), c.out.size());
        if (size < 0) c.over = true;
        if (size <= 0) break;
        c.out.erase(0, size_t(size));
        c.moved = now;
    }
    if (c.out.empty()) c.moved = now;
    else if (now - c.moved > kPatience) c.over = true;
}

void WatchRecording() {
    const bool idle = recorder::IsIdle();
    if (!idle) g_wasRecording = true;
    else if (g_wasRecording) {
        g_wasRecording = false;
        g_recordingFor = platform::kNone;
        const recorder::Result &r = recorder::Last();
        if (r.ok || !r.error.empty())
            TellAll("{\"recorded\":{\"seconds\":" + Number(r.seconds) +
                    ",\"problem\":" + (r.ok ? "null" : Quote(r.error)) + ",\"files\":" + Join(r.saved, [](const take::File &file) { return Quote(file.path); }) + "}}");
    }
    if (g_recordingFor == platform::kNone) return;
    const bool here = std::any_of(g_clients.begin(), g_clients.end(), [](const Client &c) { return c.connection == g_recordingFor; });
    if (here && engine::GetDemo().playing) return;
    recorder::Cancel();
    recorder::Stop();
}

}

namespace control {

void OnTick() {
    static bool active = [] {
        const char *address = getenv("AFX_CONTROL");
        if (!address || !*address) return false;
        std::string error;
        g_address = address;
        g_listener = platform::Listen(g_address, error);
        if (g_listener == platform::kNone) console::Print("FragFX cannot be controlled from outside: %s\n", error.c_str());
        return g_listener != platform::kNone;
    }();
    static Clock::time_point last;
    const auto now = Clock::now();
    if (!active || now - last < kPause) return;
    last = now;

    for (int fd; (fd = platform::Accept(g_listener)) != platform::kNone;) {
        Client c;
        c.connection = fd;
        Tell(c, std::string("{\"hello\":\"") + AFX_VERSION + "\"}");
        g_clients.push_back(std::move(c));
    }
    WatchRecording();
    static bool connected = false;
    if (connected == g_clients.empty()) {
        background::Keep(background::kStudio, connected = !g_clients.empty());
        std::string ignored;
        if (!connected) layering::WaitForClick(false, ignored);
    }
    if (!connected) return;

    static Clock::time_point stateMade;
    static std::string state;
    const bool newState = now - stateMade >= (recorder::IsRecording() ? kStatePauseInRecording : kStatePause);
    for (Client &c : g_clients) Read(c);
    if (newState) state = State(), stateMade = now;
    for (Client &c : g_clients) {
        if (newState) Report(c, now, state);
        Write(c, now);
        if (c.over) platform::Close(c.connection);
    }
    g_clients.erase(std::remove_if(g_clients.begin(), g_clients.end(), [](const Client &c) { return c.over; }), g_clients.end());
    mute::Listen(std::any_of(g_clients.begin(), g_clients.end(), [](const Client &c) { return c.wantsSounds; }));
}

bool RecordKey() {
    if (g_clients.empty()) return false;
    TellAll("{\"key\":\"record\"}");
    return true;
}

void OnExit() {
    if (g_listener != platform::kNone) platform::StopListening(g_listener, g_address);
}

}
