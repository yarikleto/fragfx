#include "pathedit.h"
#include "rotation.h"
#include "text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace pathedit {
namespace {

using namespace campath;
using Words = std::vector<std::string>;
using text::ReadNumber;

constexpr double kSameTime = 1e-6;

struct Change {
    Path &path;
    const Words &words;
    const Now &now;
    std::string &said;

    size_t Count() const { return words.size(); }
    const std::string &Word(size_t i) const { return words[i]; }
};

bool AnySelected(const Path &path) {
    return std::any_of(path.points.begin(), path.points.end(), [](const Point &p) { return p.selected; });
}

// The numbers of the points that a change is for.
std::vector<size_t> Chosen(const Path &path) {
    std::vector<size_t> chosen;
    const bool all = !AnySelected(path);
    for (size_t i = 0; i < path.points.size(); i++)
        if (all || path.points[i].selected) chosen.push_back(i);
    return chosen;
}

std::string NumberOf(size_t index) { return std::to_string(index + 1); }

bool ReadPointNumber(const Path &path, const std::string &word, size_t &index, std::string &problem) {
    double number = 0;
    if (!ReadNumber(word, number) || number != std::floor(number)) return false;
    if (number < 1 || number > double(path.points.size())) problem = "there is no point " + word + ".";
    else index = size_t(number) - 1;
    return true;
}

// Seconds with a sign: +2.5 or -1.
bool ReadSeconds(const std::string &word, double &seconds) {
    return word.size() > 1 && (word[0] == '+' || word[0] == '-') && isdigit(static_cast<unsigned char>(word[word[1] == '.' ? 2 : 1])) &&
           ReadNumber(word[0] == '+' ? word.substr(1) : word, seconds);
}

// A tick, or now, now+2.5 or now-1 with seconds.
bool ReadTime(const Now &now, const std::string &word, double &tick) {
    if (word.compare(0, 3, "now")) return ReadNumber(word, tick) && tick >= 0;
    double seconds = 0;
    if (word.size() > 3 && !ReadSeconds(word.substr(3), seconds)) return false;
    tick = now.tick + seconds * now.rate;
    return true;
}

bool ReadThree(const Change &c, size_t from, const double *kept, double *out) {
    for (size_t i = 0; i < 3; i++) {
        if (c.Word(from + i) == "*" && kept) out[i] = kept[i];
        else if (!ReadNumber(c.Word(from + i), out[i])) return false;
    }
    return true;
}

// Puts the points at new times and in order.
std::string Reorder(Path &path, const std::vector<double> &ticks) {
    std::vector<size_t> order(ticks.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return ticks[a] < ticks[b]; });
    std::vector<Point> points;
    for (size_t i = 0; i < order.size(); i++) {
        if (ticks[order[i]] < 0) return "point " + NumberOf(order[i]) + " would be before the start of the demo.";
        if (i && ticks[order[i]] - ticks[order[i - 1]] < kSameTime) {
            const auto [first, second] = std::minmax(order[i - 1], order[i]);
            return "points " + NumberOf(first) + " and " + NumberOf(second) + " would be at the same time.";
        }
        points.push_back(path.points[order[i]]);
        points.back().tick = ticks[order[i]];
    }
    path.points = std::move(points);
    return "";
}

std::vector<double> Ticks(const Path &path) {
    std::vector<double> ticks;
    for (const Point &p : path.points) ticks.push_back(p.tick);
    return ticks;
}

std::string Shift(Path &path, const std::vector<size_t> &chosen, double by) {
    std::vector<double> ticks = Ticks(path);
    for (size_t i : chosen) ticks[i] += by;
    return Reorder(path, ticks);
}

rotation::Vec Position(const View &v) { return {v.position[0], v.position[1], v.position[2]}; }

// Turns points around one place, which then moves to another one.
void MoveAround(Path &path, const rotation::Quat &turn, const rotation::Vec &from, const rotation::Vec &to) {
    for (size_t i : Chosen(path)) {
        View &v = path.points[i].view;
        const rotation::Vec p = rotation::Rotate(turn, Position(v) + from * -1) + to;
        v.position[0] = p.x, v.position[1] = p.y, v.position[2] = p.z;
        rotation::ToAngles(turn * rotation::FromAngles(v.angles), v.angles);
    }
}

// The middle of the box around the points.
rotation::Vec Middle(const Path &path) {
    double low[3], high[3];
    const std::vector<size_t> chosen = Chosen(path);
    for (int a = 0; a < 3; a++) {
        low[a] = high[a] = path.points[chosen[0]].view.position[a];
        for (size_t i : chosen) low[a] = std::min(low[a], path.points[i].view.position[a]), high[a] = std::max(high[a], path.points[i].view.position[a]);
    }
    return {(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, (low[2] + high[2]) / 2};
}

constexpr const char *kSelectUsage = "Usage: afx_path select all|none|invert\n"
                                     "       afx_path select [add] points <number> [number]\n"
                                     "       afx_path select [add] from <time> to <time>\n"
                                     "       afx_path select [add] from <time> count <number>\n"
                                     "A time is a tick, or now, now+2.5 or now-1 with seconds.";

std::string Select(Change &c) {
    std::vector<Point> &points = c.path.points;
    const size_t words = c.Count();
    auto tell = [&] {
        const auto count = std::count_if(points.begin(), points.end(), [](const Point &p) { return p.selected; });
        c.said = std::to_string(count) + " of " + std::to_string(points.size()) + " points selected";
        return std::string();
    };
    if (words == 2 && (c.Word(1) == "all" || c.Word(1) == "none" || c.Word(1) == "invert")) {
        for (Point &p : points) p.selected = c.Word(1) == "all" || (c.Word(1) == "invert" && !p.selected);
        return tell();
    }
    const bool add = words > 1 && c.Word(1) == "add";
    const size_t at = add ? 2 : 1;
    std::vector<size_t> found;
    std::string problem;
    if (words > at + 1 && words <= at + 3 && c.Word(at) == "points") {
        size_t first = 0, last = 0;
        if (!ReadPointNumber(c.path, c.Word(at + 1), first, problem)) return kSelectUsage;
        last = first;
        if (problem.empty() && words == at + 3 && !ReadPointNumber(c.path, c.Word(at + 2), last, problem)) return kSelectUsage;
        if (!problem.empty()) return problem;
        for (size_t i = std::min(first, last); i <= std::max(first, last); i++) found.push_back(i);
    } else if (words == at + 4 && c.Word(at) == "from" && (c.Word(at + 2) == "to" || c.Word(at + 2) == "count")) {
        const bool count = c.Word(at + 2) == "count";
        double from = 0, end = 0;
        if (!ReadTime(c.now, c.Word(at + 1), from) || !(count ? ReadNumber(c.Word(at + 3), end) && end >= 1 : ReadTime(c.now, c.Word(at + 3), end)))
            return kSelectUsage;
        if (!count && end < from) std::swap(from, end);
        for (size_t i = 0; i < points.size(); i++)
            if (points[i].tick >= from - kSameTime && (count ? found.size() + 1 <= end : points[i].tick <= end + kSameTime)) found.push_back(i);
    } else {
        return kSelectUsage;
    }
    if (found.empty()) return "there is no point in this time; the selection stays as it was.";
    if (!add) for (Point &p : points) p.selected = false;
    for (size_t i : found) points[i].selected = true;
    return tell();
}

std::string Clear(Change &c) {
    if (c.Count() != 1) return "Usage: afx_path clear";
    if (!AnySelected(c.path)) return c.path.points.clear(), c.path.offset = 0, "";
    auto &points = c.path.points;
    const size_t before = points.size();
    points.erase(std::remove_if(points.begin(), points.end(), [](const Point &p) { return p.selected; }), points.end());
    if (points.empty()) c.path.offset = 0;
    c.said = std::to_string(before - points.size()) + " selected points deleted, " + std::to_string(points.size()) + " left";
    return "";
}

std::string Move(Change &c) {
    double seconds = 0, tick = 0;
    if (c.Count() != 2) return "Usage: afx_path move <time>|+<seconds>|-<seconds>";
    const std::vector<size_t> chosen = Chosen(c.path);
    if (ReadSeconds(c.Word(1), seconds)) return Shift(c.path, chosen, seconds * c.now.rate);
    if (!ReadTime(c.now, c.Word(1), tick)) return "Usage: afx_path move <time>|+<seconds>|-<seconds>";
    return Shift(c.path, chosen, tick - c.path.points[chosen[0]].tick);
}

std::string Length(Change &c) {
    double seconds = 0;
    if (c.Count() != 2 || !ReadNumber(c.Word(1), seconds)) return "Usage: afx_path length <seconds>";
    if (seconds <= 0) return "the length must be more than 0 seconds.";
    const std::vector<size_t> chosen = Chosen(c.path);
    if (chosen.size() < 2) return "a length needs at least two points.";
    std::vector<double> ticks = Ticks(c.path);
    const double start = ticks[chosen.front()], factor = seconds * c.now.rate / (ticks[chosen.back()] - start);
    for (size_t i : chosen) ticks[i] = start + (ticks[i] - start) * factor;
    return Reorder(c.path, ticks);
}

std::string Place(Change &c) {
    const rotation::Vec middle = Middle(c.path);
    const double from[] = {middle.x, middle.y, middle.z};
    double to[3];
    if (c.Count() == 2 && c.Word(1) == "here") std::copy(c.now.view.position, c.now.view.position + 3, to);
    else if (c.Count() != 4 || !ReadThree(c, 1, from, to)) return "Usage: afx_path place here\n       afx_path place <x>|* <y>|* <z>|*";
    for (size_t i : Chosen(c.path))
        for (int a = 0; a < 3; a++)
            if (to[a] != from[a]) c.path.points[i].view.position[a] += to[a] - from[a];
    return "";
}

std::string Angles(Change &c) {
    const bool here = c.Count() == 2 && c.Word(1) == "here";
    for (size_t i : Chosen(c.path)) {
        double *angles = c.path.points[i].view.angles;
        if (here) std::copy(c.now.view.angles, c.now.view.angles + 3, angles);
        else if (c.Count() != 4 || !ReadThree(c, 1, angles, angles))
            return "Usage: afx_path angles here\n       afx_path angles <pitch>|* <yaw>|* <roll>|*";
    }
    return "";
}

std::string Fov(Change &c) {
    double fov = c.now.view.fov;
    if (c.Count() != 2 || (c.Word(1) != "here" && !ReadNumber(c.Word(1), fov))) return "Usage: afx_path fov here|<degrees>";
    for (size_t i : Chosen(c.path)) c.path.points[i].view.fov = fov;
    return "";
}

std::string TurnAll(Change &c) {
    double angles[3];
    if (c.Count() != 4 || !ReadThree(c, 1, nullptr, angles)) return "Usage: afx_path turn <pitch> <yaw> <roll>";
    const rotation::Vec middle = Middle(c.path);
    MoveAround(c.path, rotation::FromAngles(angles), middle, middle);
    return "";
}

constexpr const char *kAnchorUsage = "Usage: afx_path anchor <number>|<view> here|<view>\nA view is <x> <y> <z> <pitch> <yaw> <roll>.";

std::string Anchor(Change &c) {
    View from, to = c.now.view;
    const bool here = c.Count() > 2 && c.words.back() == "here";
    const size_t before = c.Count() - 1 - (here ? 1 : 6); // words that name the anchor
    if (c.Count() < 3 || (before != 1 && before != 6)) return kAnchorUsage;
    auto readView = [&](size_t at, View &view) { return ReadThree(c, at, nullptr, view.position) && ReadThree(c, at + 3, nullptr, view.angles); };
    if (before == 1) {
        size_t index = 0;
        std::string problem;
        if (!ReadPointNumber(c.path, c.Word(1), index, problem)) return kAnchorUsage;
        if (!problem.empty()) return problem;
        from = c.path.points[index].view;
    } else if (!readView(1, from)) {
        return kAnchorUsage;
    }
    if (!here && !readView(1 + before, to)) return kAnchorUsage;
    MoveAround(c.path, rotation::FromAngles(to.angles) * rotation::FromAngles(from.angles).Inverse(), Position(from), Position(to));
    return "";
}

constexpr const char *kOffsetUsage = "Usage: afx_path offset now[#<number>][+|-<seconds>]\n"
                                     "       afx_path offset +<seconds>|-<seconds>\n"
                                     "       afx_path offset none";

std::string Offset(Change &c) {
    double by = 0, seconds = 0;
    if (c.Count() != 2) return kOffsetUsage;
    std::string word = c.Word(1);
    if (word == "none") {
        by = -c.path.offset;
    } else if (ReadSeconds(word, seconds)) {
        by = seconds * c.now.rate;
    } else if (!word.compare(0, 3, "now")) {
        size_t index = 0;
        if (word.size() > 3 && word[3] == '#') {
            const size_t end = std::min(word.find_first_of("+-", 4), word.size());
            std::string problem;
            if (!ReadPointNumber(c.path, word.substr(4, end - 4), index, problem)) return kOffsetUsage;
            if (!problem.empty()) return problem;
            word = "now" + word.substr(end);
        }
        double tick = 0;
        if (!ReadTime(c.now, word, tick)) return kOffsetUsage;
        by = tick - c.path.points[index].tick;
    } else {
        return kOffsetUsage;
    }
    std::vector<double> ticks = Ticks(c.path);
    for (double &tick : ticks) tick += by;
    if (const std::string problem = Reorder(c.path, ticks); !problem.empty()) return problem;
    c.path.offset = word == "none" ? 0 : c.path.offset + by;
    char text[80];
    snprintf(text, sizeof text, "the path is shifted by %+.3f seconds", c.path.offset / c.now.rate);
    c.said = text;
    return "";
}

std::string Smooth(Change &c) {
    const auto part = c.Count() == 3 ? std::find(std::begin(kPartNames), std::end(kPartNames), c.Word(1)) - std::begin(kPartNames) : kParts;
    if (part == kParts || (c.Word(2) != "line" && c.Word(2) != "curve")) return "Usage: afx_path smooth position|angles|fov line|curve";
    c.path.straight[part] = c.Word(2) == "line";
    return "";
}

std::string Hold(Change &c) {
    if (c.Count() != 2 || (c.Word(1) != "on" && c.Word(1) != "off")) return "Usage: afx_path hold on|off";
    c.path.hold = c.Word(1) == "on";
    return "";
}

const struct { const char *name; std::string (*run)(Change &); bool needsPoints; } kVerbs[] = {
    {"select", Select, true}, {"clear", Clear, false}, {"move", Move, true},     {"length", Length, true}, {"place", Place, true},
    {"angles", Angles, true}, {"fov", Fov, true},      {"turn", TurnAll, true},  {"anchor", Anchor, true}, {"offset", Offset, true},
    {"smooth", Smooth, false}, {"hold", Hold, false},
};

} // namespace

bool Knows(const std::string &verb) {
    return std::any_of(std::begin(kVerbs), std::end(kVerbs), [&](const auto &v) { return verb == v.name; });
}

std::string Run(Path &path, const Words &words, const Now &now, std::string &said) {
    for (const auto &verb : kVerbs) {
        if (words[0] != verb.name) continue;
        if (verb.needsPoints && path.points.empty()) return "the path has no points.";
        Path changed = path;
        std::string news;
        Change change{changed, words, now, news};
        if (std::string problem = verb.run(change); !problem.empty()) return problem;
        if (const std::string problem = Check(changed.points, 0); !problem.empty()) return problem + ".";
        path = std::move(changed);
        said = news;
        return "";
    }
    return "unknown command " + words[0] + ".";
}

} // namespace pathedit
