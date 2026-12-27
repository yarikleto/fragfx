#include "views.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace views {
namespace {

using campath::View;

constexpr const char *kUsage = "Usage: afx_cam views add|remove <name>\n       afx_cam views show <name> [position] [angles] [fov]\n"
                               "       afx_cam views list|clear\n       afx_cam views save|load <file>";
constexpr size_t kMost = 1000;

std::string Line(const std::string &name, const View &v) {
    char text[200];
    snprintf(text, sizeof text, ": position %.1f %.1f %.1f  angles %.1f %.1f %.1f  fov %.1f", v.position[0], v.position[1], v.position[2],
             v.angles[0], v.angles[1], v.angles[2], v.fov);
    return name + text;
}

} // namespace

Result Run(pathfile::Views &views, const std::vector<std::string> &words, const View &shown, const View &aim) {
    Result r;
    const std::string verb = words.empty() ? "" : words[0], name = words.size() > 1 ? words[1] : "";
    if (verb == "list" && words.size() == 1) {
        for (const auto &[stored, view] : views) r.said += Line(stored, view) + "\n";
        r.said += std::to_string(views.size()) + " views";
    } else if (verb == "clear" && words.size() == 1) {
        r.changed = !views.empty();
        views.clear();
    } else if (verb == "add" && words.size() == 2) {
        if (!pathfile::IsViewName(name)) return r.problem = "a name has 1 to 60 bytes and no quotes or backslashes.", r;
        if (views.size() >= kMost && !views.count(name)) return r.problem = "there are too many views.", r;
        View view = shown;
        for (double &angle : view.angles) angle = std::remainder(angle, 360);
        if (const std::string problem = campath::Check(view); !problem.empty()) return r.problem = problem + ".", r;
        r.said = (views.count(name) ? "replaced " : "stored ") + Line(name, view);
        views[name] = view;
        r.changed = true;
    } else if ((verb == "remove" && words.size() == 2) || (verb == "show" && words.size() > 1)) {
        const auto found = views.find(name);
        if (found == views.end()) return r.problem = "there is no view " + name + ".", r;
        if (verb == "remove") return views.erase(found), r.changed = true, r;
        const std::vector<std::string> parts(words.begin() + 2, words.end());
        for (const std::string &part : parts)
            if (std::find(std::begin(campath::kPartNames), std::end(campath::kPartNames), part) == std::end(campath::kPartNames)) return r.problem = kUsage, r;
        auto wanted = [&](campath::Part part) {
            return parts.empty() || std::find(parts.begin(), parts.end(), campath::kPartNames[part]) != parts.end();
        };
        r.moved = true;
        r.view = aim;
        if (wanted(campath::kPosition)) std::copy(found->second.position, found->second.position + 3, r.view.position);
        if (wanted(campath::kAngles)) std::copy(found->second.angles, found->second.angles + 3, r.view.angles);
        if (wanted(campath::kFov)) r.view.fov = found->second.fov;
    } else {
        r.problem = kUsage;
    }
    return r;
}

} // namespace views
