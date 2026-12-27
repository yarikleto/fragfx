#include "mute.h"
#include "console.h"
#include "engine.h"
#include "playback.h"
#include "text.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <map>
#include <mutex>

namespace {

struct Kind {
    const char *name;
    std::vector<const char *> files; // parts of the names of its files
};
// The first kind that fits counts: the folder "radio" has a few radio messages, but mostly the announcer.
const Kind kKinds[] = {
    {"radio", {"player/vo/", "radio/legacy", "radio/radio_cutoff"}},
    {"announcer", {"radio/"}},
    {"music", {"music/"}},
    {"voice", {}},
};
constexpr const char *kUsage = "Usage: afx_mute <kind> [kind] [kind] [kind]\n       afx_mute none\n       afx_mute add <name>\n"
                               "       afx_mute remove <name>|<number>\n       afx_mute list\n       afx_mute show on|off";
constexpr const char *kUnsupported = "sounds cannot be muted in this game version.";
constexpr size_t kMostNews = 256, kMostHeard = 40;

// Sounds begin on several threads, so what Plays() needs is behind this lock.
std::mutex g_lock;
mute::Choice g_muted;
std::vector<mute::Sound> g_news; // not yet handled by OnTick()
bool g_wantsNews = false;

// Main thread only.
bool g_showing = false, g_listening = false;
std::vector<mute::Sound> g_heard;

bool Contains(const std::vector<std::string> &list, const std::string &entry) { return std::find(list.begin(), list.end(), entry) != list.end(); }
bool HasPart(const std::string &file, const std::string &part) { return text::Fits("*" + part + "*", file); }

bool IsMuted(const std::string &file) {
    for (const std::string &name : g_muted.names)
        if (HasPart(file, name)) return true;
    if (g_muted.kinds.empty()) return false;
    for (const Kind &kind : kKinds)
        for (const char *part : kind.files)
            if (HasPart(file, part)) return Contains(g_muted.kinds, kind.name);
    return false;
}

// Signs in front of a name tell the game how to play it.
std::string Clean(std::string file) {
    file.erase(file.begin(), std::find_if(file.begin(), file.end(), [](unsigned char c) { return isalnum(c); }));
    std::replace(file.begin(), file.end(), '\\', '/');
    return file;
}

bool Plays(const char *file) {
    std::lock_guard<std::mutex> hold(g_lock);
    const bool muted = IsMuted(file);
    if (g_wantsNews && g_news.size() < kMostNews) g_news.push_back({file, muted});
    return !muted;
}

bool Hook() {
    static bool hooked = false;
    return hooked || (hooked = engine::HookSounds(Plays));
}

std::string List(const std::vector<std::string> &kinds) {
    std::string list;
    for (const std::string &kind : kinds) list += (list.empty() ? "" : ", ") + kind;
    return list.empty() ? "none" : list;
}

void PrintChoice() {
    console::Print("afx_mute: %s\n", List(g_muted.kinds).c_str());
    for (size_t i = 0; i < g_muted.names.size(); i++) console::Print("%zu: %s\n", i + 1, g_muted.names[i].c_str());
}

void WantNews() {
    std::lock_guard<std::mutex> hold(g_lock);
    g_wantsNews = (g_showing || g_listening) && Hook();
}

void PrintOnceASecond(const mute::Sound &sound) {
    using Clock = std::chrono::steady_clock;
    static std::map<std::string, Clock::time_point> printed;
    const auto now = Clock::now();
    Clock::time_point &last = printed[sound.name];
    if (now - last < std::chrono::seconds(1)) return;
    last = now;
    console::Print("sound: %s%s\n", sound.name.c_str(), sound.muted ? " (muted)" : "");
}

} // namespace

namespace mute {

bool Set(const Choice &choice, std::string &error) {
    std::vector<std::string> all;
    Choice muted;
    for (const Kind &kind : kKinds) {
        all.push_back(kind.name);
        if (Contains(choice.kinds, kind.name)) muted.kinds.push_back(kind.name);
    }
    for (const std::string &kind : choice.kinds)
        if (!Contains(all, kind)) return error = "unknown kind of sound '" + kind + "'. There are: " + List(all) + ".", false;
    for (const std::string &name : choice.names)
        if (!Contains(muted.names, name)) muted.names.push_back(name);
    if ((!muted.kinds.empty() || !muted.names.empty()) && !Hook()) return error = kUnsupported, false;
    playback::MuteVoices(Contains(muted.kinds, "voice"));
    std::lock_guard<std::mutex> hold(g_lock);
    g_muted = muted;
    return true;
}

const Choice &Now() { return g_muted; }

void Listen(bool on) {
    if (on == g_listening) return;
    g_heard.clear();
    g_listening = on;
    WantNews();
}

const std::vector<Sound> &Heard() { return g_heard; }

void OnTick() {
    if (!g_showing && !g_listening) return;
    std::vector<Sound> news;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        news.swap(g_news);
    }
    for (Sound &sound : news) {
        sound.name = Clean(sound.name);
        if (g_showing) PrintOnceASecond(sound);
        const auto old = std::find_if(g_heard.begin(), g_heard.end(), [&](const Sound &s) { return s.name == sound.name; });
        if (old != g_heard.end()) old->muted = sound.muted;
        else g_heard.insert(g_heard.begin(), sound);
        if (g_heard.size() > kMostHeard) g_heard.pop_back();
    }
}

std::string Command(const sdk::CCommand &args) {
    const std::vector<std::string> words = text::Words(args.AllArgs());
    const std::string verb = words.empty() ? "list" : words[0], value = words.size() == 2 ? words[1] : "";
    Choice choice = g_muted;
    std::string error;
    if (verb == "list" && words.size() < 2) return PrintChoice(), "";
    if (verb == "show") {
        if (value != "on" && value != "off") return kUsage;
        if (value == "on" && !Hook()) return kUnsupported;
        g_showing = value == "on";
        WantNews();
        return "";
    }
    if (verb == "add") {
        if (value.empty()) return kUsage;
        if (!text::IsSoundName(value)) return "this is not a part of the name of a sound.";
        choice.names.push_back(value);
    } else if (verb == "remove") {
        if (value.empty()) return kUsage;
        char *end = nullptr;
        const unsigned long number = strtoul(value.c_str(), &end, 10);
        auto entry = std::find(choice.names.begin(), choice.names.end(), value);
        if (entry == choice.names.end() && !*end && number && number <= choice.names.size()) entry = choice.names.begin() + long(number - 1);
        if (entry == choice.names.end()) return "'" + value + "' is not muted. afx_mute list shows what is.";
        choice.names.erase(entry);
    } else if (verb == "none" && words.size() == 1) {
        choice = {};
    } else choice.kinds = words;
    Set(choice, error);
    return error;
}

} // namespace mute
