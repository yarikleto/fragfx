#include "pathfile.h"
#include "rotation.h"
#include "text.h"
#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <utility>

namespace pathfile {
namespace {

using namespace campath;

// Just enough JSON for our files.
struct Json {
    enum Type { Number, Text, Truth, List, Object, Other } type = Other;
    double number = 0;
    std::string text;
    std::vector<std::pair<std::string, Json>> items; // names are empty in lists
};

class Parser {
public:
    explicit Parser(const std::string &s) : s_(s) {}
    bool Document(Json &out) { return Value(out, 0) && Peek() == 0 && at_ >= s_.size(); }

private:
    char Peek() {
        while (at_ < s_.size() && std::string(" \t\r\n").find(s_[at_]) != std::string::npos) at_++;
        return at_ < s_.size() ? s_[at_] : 0;
    }
    bool Take(char c) { return Peek() == c && ++at_; }
    bool String(std::string &out) {
        if (!Take('"')) return false;
        for (; at_ < s_.size() && s_[at_] != '"'; at_++) {
            if (s_[at_] == '\\' && ++at_ >= s_.size()) return false;
            out += s_[at_]; // names in path files need no escapes, so they are not decoded
        }
        return at_ < s_.size() && ++at_;
    }
    bool Items(Json &out, char end, int depth) {
        at_++;
        if (Take(end)) return true;
        do {
            std::string name;
            if (out.type == Json::Object && !(String(name) && Take(':'))) return false;
            Json item;
            if (!Value(item, depth + 1)) return false;
            out.items.emplace_back(name, std::move(item));
        } while (Take(','));
        return Take(end);
    }
    bool Value(Json &out, int depth) {
        char c = Peek();
        if (depth > 16) return false;
        if (c == '{') return out.type = Json::Object, Items(out, '}', depth);
        if (c == '[') return out.type = Json::List, Items(out, ']', depth);
        if (c == '"') return out.type = Json::Text, String(out.text);
        for (const char *word : {"true", "false", "null"})
            if (s_.compare(at_, std::char_traits<char>::length(word), word) == 0) {
                at_ += std::char_traits<char>::length(word);
                if (*word != 'n') out.type = Json::Truth, out.number = *word == 't';
                return true;
            }
        size_t end = std::min(s_.find_first_not_of("+-.0123456789eE", at_), s_.size());
        std::istringstream in(s_.substr(at_, end - at_));
        in.imbue(std::locale::classic()); // the game may have set another decimal separator
        at_ = end;
        out.type = Json::Number;
        return in >> out.number && in.peek() == EOF;
    }

    const std::string &s_;
    size_t at_ = 0;
};

std::string Quote(const std::string &text) {
    std::string out = "\"";
    for (char c : text) out += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
    return out + '"';
}

std::string Format(double value) {
    for (int precision = 6;; precision++) {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.precision(precision);
        out << value;
        std::istringstream in(out.str());
        in.imbue(std::locale::classic());
        double back = 0;
        if (precision >= 17 || (in >> back && back == value)) return out.str();
    }
}

std::string WriteView(const View &v) {
    auto list = [](const double *n) { return "[" + Format(n[0]) + ", " + Format(n[1]) + ", " + Format(n[2]) + "]"; };
    return "\"position\": " + list(v.position) + ", \"angles\": " + list(v.angles) + ", \"fov\": " + Format(v.fov);
}

bool ReadThree(const Json &json, double *out) {
    if (json.type != Json::List || json.items.size() != 3) return false;
    for (int i = 0; i < 3; i++) {
        if (json.items[i].second.type != Json::Number) return false;
        out[i] = json.items[i].second.number;
    }
    return true;
}

// `more` reads what a view does not have. It returns whether it knows the name.
template <typename More> std::string ReadView(const Json &json, View &view, More more) {
    if (json.type != Json::Object) return "must be a JSON object";
    bool position = false, angles = false, fov = false;
    for (const auto &[name, value] : json.items) {
        std::string problem;
        if (name == "position") {
            if (!(position = ReadThree(value, view.position))) return "position must be three numbers";
        } else if (name == "angles") {
            if (!(angles = ReadThree(value, view.angles))) return "angles must be three numbers";
        } else if (name == "fov") {
            if (!(fov = value.type == Json::Number)) return "fov must be a number";
            view.fov = value.number;
        } else if (!more(name, value, problem)) {
            return "unknown setting: " + name;
        }
        if (!problem.empty()) return problem;
    }
    return !position ? "position is missing" : !angles ? "angles is missing" : !fov ? "fov is missing" : "";
}

std::string ReadPoint(const Json &json, Point &point) {
    bool tick = false;
    const std::string problem = ReadView(json, point.view, [&](const std::string &name, const Json &value, std::string &wrong) {
        if (name == "tick") {
            tick = value.type == Json::Number && std::fabs(value.number) <= kMostTicks;
            if (!tick) wrong = "tick must be a number";
            point.tick = value.number;
        } else if (name == "selected") {
            if (value.type != Json::Truth) wrong = "selected must be true or false";
            point.selected = value.number != 0;
        } else {
            return false;
        }
        return true;
    });
    return !problem.empty() ? problem : tick ? "" : "tick is missing";
}

std::string ReadSmooth(const Json &json, Path &path) {
    if (json.type != Json::Object) return "smooth must be a JSON object";
    for (const auto &[name, value] : json.items) {
        const auto part = std::find(std::begin(kPartNames), std::end(kPartNames), name) - std::begin(kPartNames);
        if (part == kParts) return "unknown setting: " + name;
        if (value.type != Json::Text || (value.text != "line" && value.text != "curve")) return name + " must be line or curve";
        path.straight[part] = value.text == "line";
    }
    return "";
}

// Just enough XML for the files of HLAE: elements and their attributes.
struct Tag {
    std::string name;
    std::map<std::string, std::string> attributes;
    enum { kOpens, kCloses, kBoth } kind = kOpens;
};

class XmlReader {
public:
    explicit XmlReader(const std::string &s) : s_(s) {}

    // Calls `visit` for every element with the names of those around it. False if the text is damaged.
    template <typename Visit> bool Read(Visit visit) {
        std::vector<std::string> open;
        bool any = false;
        for (;;) {
            at_ = s_.find('<', at_);
            if (at_ == std::string::npos) return any && open.empty();
            if (Skip("<!--", "-->") || Skip("<?", "?>") || Skip("<!", ">")) continue;
            Tag tag;
            if (!Element(tag)) return false;
            if (tag.kind == Tag::kCloses) {
                if (open.empty() || open.back() != tag.name) return false;
                open.pop_back();
                continue;
            }
            any = true;
            visit(open, tag);
            if (tag.kind == Tag::kOpens) open.push_back(tag.name);
        }
    }

private:
    bool Skip(const char *begin, const char *end) {
        if (s_.compare(at_, std::char_traits<char>::length(begin), begin)) return false;
        const size_t found = s_.find(end, at_);
        at_ = found == std::string::npos ? s_.size() : found + 1;
        return true;
    }
    void Blanks() { at_ = std::min(s_.find_first_not_of(" \t\r\n", at_), s_.size()); }
    bool Take(char c) { return at_ < s_.size() && s_[at_] == c && ++at_; }
    std::string Name() {
        const size_t from = at_;
        at_ = std::min(s_.find_first_of(" \t\r\n=/><\"'", at_), s_.size());
        return s_.substr(from, at_ - from);
    }
    static std::string Decode(std::string text) {
        const std::pair<const char *, const char *> codes[] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&amp;", "&"}};
        for (const auto &[code, plain] : codes)
            for (size_t at = 0; (at = text.find(code, at)) != std::string::npos; at++) text.replace(at, std::char_traits<char>::length(code), plain);
        return text;
    }
    bool Element(Tag &tag) {
        at_++;
        if (Take('/')) tag.kind = Tag::kCloses;
        if ((tag.name = Name()).empty()) return false;
        for (;;) {
            Blanks();
            if (Take('>')) return true;
            if (Take('/')) return tag.kind = Tag::kBoth, Take('>');
            const std::string name = Name();
            Blanks();
            if (name.empty() || !Take('=')) return false;
            Blanks();
            const char quote = Take('"') ? '"' : Take('\'') ? '\'' : 0;
            const size_t end = quote ? s_.find(quote, at_) : std::string::npos;
            if (end == std::string::npos) return false;
            tag.attributes[name] = Decode(s_.substr(at_, end - at_));
            at_ = end + 1;
        }
    }

    const std::string &s_;
    size_t at_ = 0;
};

// Reads attributes that are numbers and remembers the first one that is not.
struct Numbers {
    const Tag &tag;
    std::string &problem;
    bool Has(const char *name) const { return tag.attributes.count(name); }
    double Get(const char *name, double usual) const {
        const auto found = tag.attributes.find(name);
        double value = usual;
        if (found != tag.attributes.end() && !text::ReadNumber(found->second, value) && problem.empty())
            problem = std::string(name) + " must be a number";
        return value;
    }
    View GetView() const {
        View v;
        const char *const axes[] = {"x", "y", "z"}, *const angles[] = {"ry", "rz", "rx"};
        for (int a = 0; a < 3; a++) v.position[a] = Get(axes[a], 0), v.angles[a] = std::remainder(Get(angles[a], 0), 360);
        v.fov = Get("fov", 90);
        return v;
    }
};

bool ReadQuaternion(const Numbers &numbers, View &view) {
    if (!numbers.Has("qw") || !numbers.Has("qx") || !numbers.Has("qy") || !numbers.Has("qz")) return true;
    rotation::Quat q{numbers.Get("qw", 1), numbers.Get("qx", 0), numbers.Get("qy", 0), numbers.Get("qz", 0)};
    const double length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    if (!(length > 1e-6)) return false;
    rotation::ToAngles({q.w / length, q.x / length, q.y / length, q.z / length}, view.angles);
    return true;
}

std::string Escape(const std::string &text) {
    std::string out;
    for (char c : text) out += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : c == '"' ? "&quot;" : std::string(1, c);
    return out;
}

std::string Attribute(const char *name, double value) { return std::string(" ") + name + "=\"" + Format(value) + "\""; }
std::string ViewAttributes(const View &v) {
    return Attribute("x", v.position[0]) + Attribute("y", v.position[1]) + Attribute("z", v.position[2]) + Attribute("fov", v.fov) +
           Attribute("rx", v.angles[2]) + Attribute("ry", v.angles[0]) + Attribute("rz", v.angles[1]);
}

constexpr const char *kXml = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
constexpr const char *kInterpolation[kParts] = {"positionInterp", "rotationInterp", "fovInterp"};
constexpr const char *kLinear[kParts] = {"linear", "sLinear", "linear"};

using Around = std::vector<std::string>;

} // namespace

bool IsXml(const std::string &text) {
    const size_t mark = text.compare(0, 3, "\xef\xbb\xbf") ? 0 : 3;
    const size_t first = text.find_first_not_of(" \t\r\n", mark);
    return first != std::string::npos && text[first] == '<';
}

std::string ToJson(const Path &path) {
    std::string out = "{ \"points\": [", straight;
    for (size_t i = 0; i < path.points.size(); i++) {
        const Point &p = path.points[i];
        out += std::string(i ? "," : "") + "\n  { \"tick\": " + Format(p.tick) + ", " + WriteView(p.view) + (p.selected ? ", \"selected\": true }" : " }");
    }
    out += "\n]";
    for (int part = 0; part < kParts; part++)
        if (path.straight[part]) straight += std::string(straight.empty() ? "" : ", ") + "\"" + kPartNames[part] + "\": \"line\"";
    if (!straight.empty()) out += ", \"smooth\": { " + straight + " }";
    if (!path.hold) out += ", \"hold\": false";
    if (path.offset != 0) out += ", \"offset\": " + Format(path.offset);
    return out + " }\n";
}

bool FromJson(const std::string &text, Path &path, std::string &error, size_t least) {
    Json json;
    if (!Parser(text).Document(json)) return error = "not valid JSON", false;
    if (json.type != Json::Object) return error = "must be a JSON object with a list named points", false;
    Path read;
    bool points = false;
    for (const auto &[name, value] : json.items) {
        if (name == "points" && value.type == Json::List) {
            points = true;
            for (const auto &item : value.items) {
                Point point;
                if (!(error = ReadPoint(item.second, point)).empty())
                    return error = "point " + std::to_string(read.points.size() + 1) + ": " + error, false;
                read.points.push_back(point);
            }
        } else if (name == "smooth") {
            if (!(error = ReadSmooth(value, read)).empty()) return false;
        } else if (name == "hold") {
            if (value.type != Json::Truth) return error = "hold must be true or false", false;
            read.hold = value.number != 0;
        } else if (name == "offset") {
            if (value.type != Json::Number) return error = "offset must be a number", false;
            read.offset = value.number;
        } else if (name != "points") {
            return error = "unknown setting: " + name, false;
        }
    }
    if (!points) return error = "must be a JSON object with a list named points", false;
    if (!(error = Check(read.points, least)).empty()) return false;
    path = std::move(read);
    return true;
}

std::string ToXml(const Path &path, const Clock &clock) {
    std::string out = std::string(kXml) + "<campath";
    for (int part = 0; part < kParts; part++)
        if (path.straight[part]) out += std::string(" ") + kInterpolation[part] + "=\"" + kLinear[part] + "\"";
    if (path.offset != 0) out += Attribute("offset", path.offset / clock.rate);
    if (path.hold) out += " hold=\"\"";
    out += ">\n\t<points>\n";
    for (const Point &p : path.points) {
        const rotation::Quat q = rotation::FromAngles(p.view.angles);
        out += "\t\t<p" + Attribute("t", clock.zero + (p.tick - path.offset) / clock.rate) + ViewAttributes(p.view) + Attribute("qw", q.w) +
               Attribute("qx", q.x) + Attribute("qy", q.y) + Attribute("qz", q.z) + (p.selected ? " selected=\"\"/>\n" : "/>\n");
    }
    return out + "\t</points>\n</campath>\n";
}

bool FromXml(const std::string &text, const Clock &clock, Path &path, std::string &error) {
    Path read;
    read.hold = false;
    bool found = false;
    std::string problem;
    const bool whole = XmlReader(text).Read([&](const Around &around, const Tag &tag) {
        if (!problem.empty()) return;
        const Numbers numbers{tag, problem};
        if (around.empty() && tag.name == "campath") {
            found = true;
            for (int part = 0; part < kParts; part++) {
                const auto way = tag.attributes.find(kInterpolation[part]);
                read.straight[part] = way != tag.attributes.end() && text::Fits(kLinear[part], way->second);
            }
            read.offset = numbers.Get("offset", 0) * clock.rate;
            read.hold = numbers.Has("hold");
        } else if (around == Around{"campath", "points"} && tag.name == "p" && numbers.Has("t")) {
            Point point;
            point.tick = (numbers.Get("t", 0) - clock.zero) * clock.rate + read.offset;
            point.view = numbers.GetView();
            point.selected = numbers.Has("selected");
            if (!ReadQuaternion(numbers, point.view)) problem = "qw, qx, qy and qz are no rotation";
            read.points.push_back(point);
            if (!problem.empty()) problem = "point " + std::to_string(read.points.size()) + ": " + problem;
        }
    });
    if (!whole) return error = "not valid XML", false;
    if (!found) return error = "not a camera path of HLAE", false;
    if (!problem.empty()) return error = problem, false;
    std::stable_sort(read.points.begin(), read.points.end(), [](const Point &a, const Point &b) { return a.tick < b.tick; });
    if (!read.points.empty() && read.points.front().tick < 0) return error = "the path begins before this demo; it belongs to another one", false;
    if (!(error = Check(read.points)).empty()) return false;
    path = std::move(read);
    return true;
}

bool IsViewName(const std::string &name) {
    return !name.empty() && name.size() <= 60 && std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == '"' || c == '\\'; });
}

std::string ToJson(const Views &views) {
    std::string all;
    for (const auto &[name, view] : views) all += std::string(all.empty() ? "" : ",") + "\n  " + Quote(name) + ": { " + WriteView(view) + " }";
    return "{ \"views\": {" + all + "\n} }\n";
}

bool FromJson(const std::string &text, Views &views, std::string &error) {
    Json json;
    if (!Parser(text).Document(json)) return error = "not valid JSON", false;
    if (json.type != Json::Object || json.items.size() != 1 || json.items[0].first != "views" || json.items[0].second.type != Json::Object)
        return error = "must be a JSON object with an object named views", false;
    Views read;
    for (const auto &[name, value] : json.items[0].second.items) {
        View view;
        error = !IsViewName(name) ? "not a name" : ReadView(value, view, [](const std::string &, const Json &, std::string &) { return false; });
        if (error.empty()) error = Check(view);
        if (!error.empty()) return error = "view " + name + ": " + error, false;
        read[name] = view;
    }
    views = std::move(read);
    return true;
}

std::string ToXml(const Views &views) {
    std::string out = std::string(kXml) + "<mirvInput>\n\t<states>\n";
    for (const auto &[name, view] : views) out += "\t\t<s name=\"" + Escape(name) + "\"" + ViewAttributes(view) + "/>\n";
    return out + "\t</states>\n</mirvInput>\n";
}

bool FromXml(const std::string &text, Views &views, std::string &error) {
    Views read;
    bool found = false;
    std::string problem;
    const bool whole = XmlReader(text).Read([&](const Around &around, const Tag &tag) {
        found |= around.empty() && tag.name == "mirvInput";
        const auto name = tag.attributes.find("name");
        if (!problem.empty() || around != Around{"mirvInput", "states"} || tag.name != "s" || name == tag.attributes.end()) return;
        const View view = Numbers{tag, problem}.GetView();
        if (problem.empty()) problem = IsViewName(name->second) ? Check(view) : "not a name";
        if (!problem.empty()) problem = "view " + name->second + ": " + problem;
        read[name->second] = view;
    });
    if (!whole) return error = "not valid XML", false;
    if (!found) return error = "not a file with views of HLAE", false;
    if (!problem.empty()) return error = problem, false;
    views = std::move(read);
    return true;
}

} // namespace pathfile
