#include "campath.h"
#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <utility>

namespace campath {
namespace {

constexpr double kDegrees = 57.295779513082320877;

struct Vec {
    double x = 0, y = 0, z = 0;
    Vec operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec operator+(const Vec &o) const { return {x + o.x, y + o.y, z + o.z}; }
};

struct Quat {
    double w = 1, x = 0, y = 0, z = 0;
    Quat operator*(const Quat &o) const {
        return {w * o.w - x * o.x - y * o.y - z * o.z, w * o.x + x * o.w + y * o.z - z * o.y,
                w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w};
    }
    Quat Inverse() const { return {w, -x, -y, -z}; }
};

// A rotation given as axis times angle, and back. Log takes the shorter way round.
Quat Exp(const Vec &v) {
    double angle = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    double s = angle < 1e-9 ? 0.5 : std::sin(angle / 2) / angle;
    return {std::cos(angle / 2), v.x * s, v.y * s, v.z * s};
}
Vec Log(const Quat &q) {
    double sign = q.w < 0 ? -1 : 1, n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    double s = n < 1e-9 ? 2 * sign : 2 * sign * std::atan2(n, std::fabs(q.w)) / n;
    return Vec{q.x, q.y, q.z} * s;
}

Quat FromAngles(const double *a) {
    return Exp({0, 0, a[1] / kDegrees}) * Exp({0, a[0] / kDegrees, 0}) * Exp({a[2] / kDegrees, 0, 0});
}
void ToAngles(const Quat &q, double *a) {
    double sine = 2 * (q.w * q.y - q.x * q.z);
    a[0] = std::asin(std::max(-1.0, std::min(1.0, sine))) * kDegrees;
    a[1] = std::atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z)) * kDegrees;
    a[2] = std::atan2(2 * (q.w * q.x + q.y * q.z), 1 - 2 * (q.x * q.x + q.y * q.y)) * kDegrees;
}

// Speed at point i from the average speeds of the segments around it; the nearer point counts more.
template <typename Speed> auto SpeedAt(const std::vector<Point> &p, size_t i, Speed segment) {
    if (i == 0) return segment(0);
    if (i + 1 == p.size()) return segment(i - 1);
    double before = p[i].tick - p[i - 1].tick, after = p[i + 1].tick - p[i].tick;
    return segment(i - 1) * (after / (before + after)) + segment(i) * (before / (before + after));
}

// Position and field of view: a cubic curve with the given speeds at both ends.
double Curve(const std::vector<Point> &p, size_t i, double u, double (*get)(const View &, int), int axis) {
    auto value = [&](size_t k) { return get(p[k].view, axis); };
    auto speed = [&](size_t k) { return (value(k + 1) - value(k)) / (double(p[k + 1].tick) - p[k].tick); };
    double h = double(p[i + 1].tick) - p[i].tick;
    double a = value(i), b = value(i + 1), va = SpeedAt(p, i, speed) * h, vb = SpeedAt(p, i + 1, speed) * h;
    double u2 = u * u, u3 = u2 * u;
    return a * (2 * u3 - 3 * u2 + 1) + va * (u3 - 2 * u2 + u) + b * (3 * u2 - 2 * u3) + vb * (u3 - u2);
}

// Direction: the same kind of curve for rotations, a Bezier curve in cumulative form
// (Kim, Kim and Shin, "A general construction scheme for unit quaternion curves", 1995).
Quat Turn(const std::vector<Point> &p, size_t i, double u) {
    auto rotation = [&](size_t k) { return FromAngles(p[k].view.angles); };
    auto speed = [&](size_t k) {
        return Log(rotation(k).Inverse() * rotation(k + 1)) * (1 / (double(p[k + 1].tick) - p[k].tick));
    };
    double h = double(p[i + 1].tick) - p[i].tick, r = 1 - u;
    Vec first = SpeedAt(p, i, speed) * (h / 3), last = SpeedAt(p, i + 1, speed) * (h / 3);
    Vec middle = Log((rotation(i) * Exp(first)).Inverse() * (rotation(i + 1) * Exp(last * -1)));
    return rotation(i) * Exp(first * (1 - r * r * r)) * Exp(middle * (u * u * (3 - 2 * u))) * Exp(last * (u * u * u));
}

// Just enough JSON for path files.
struct Json {
    enum Type { Number, Text, List, Object, Other } type = Other;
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
            if (s_.compare(at_, std::char_traits<char>::length(word), word) == 0)
                return at_ += std::char_traits<char>::length(word), true;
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

std::string ReadPoint(const Json &json, Point &point) {
    if (json.type != Json::Object) return "must be a JSON object";
    int seen = 0;
    auto numbers = [](const Json &v, double *out) {
        if (v.type != Json::List || v.items.size() != 3) return false;
        for (int i = 0; i < 3; i++) {
            if (v.items[i].second.type != Json::Number) return false;
            out[i] = v.items[i].second.number;
        }
        return true;
    };
    for (auto &item : json.items) {
        const Json &v = item.second;
        if (item.first == "tick") {
            if (v.type != Json::Number || v.number != std::floor(v.number) || std::fabs(v.number) > 1e9)
                return "tick must be a whole number";
            point.tick = int(v.number), seen |= 1;
        } else if (item.first == "position") {
            if (!numbers(v, point.view.position)) return "position must be three numbers";
            seen |= 2;
        } else if (item.first == "angles") {
            if (!numbers(v, point.view.angles)) return "angles must be three numbers";
            seen |= 4;
        } else if (item.first == "fov") {
            if (v.type != Json::Number) return "fov must be a number";
            point.view.fov = v.number, seen |= 8;
        } else {
            return "unknown setting: " + item.first;
        }
    }
    return seen & 1 ? seen & 2 ? seen & 4 ? seen & 8 ? "" : "fov is missing" : "angles is missing"
                    : "position is missing" : "tick is missing";
}

} // namespace

View Evaluate(const std::vector<Point> &points, double tick) {
    if (tick <= points.front().tick) return points.front().view;
    if (tick >= points.back().tick) return points.back().view;
    size_t i = 0;
    while (tick >= points[i + 1].tick) i++;
    double u = (tick - points[i].tick) / (double(points[i + 1].tick) - points[i].tick);
    if (u == 0) return points[i].view;
    View v;
    for (int axis = 0; axis < 3; axis++)
        v.position[axis] = Curve(points, i, u, [](const View &w, int a) { return w.position[a]; }, axis);
    v.fov = Curve(points, i, u, [](const View &w, int) { return w.fov; }, 0);
    v.fov = std::max(kMinFov, std::min(kMaxFov, v.fov)); // the curve can swing a little past its points
    ToAngles(Turn(points, i, u), v.angles);
    return v;
}

std::string Check(const std::vector<Point> &points, size_t least) {
    if (points.size() < least) return "a path needs at least two points";
    for (size_t i = 0; i < points.size(); i++) {
        const View &v = points[i].view;
        std::string where = "point " + std::to_string(i + 1) + ": ";
        if (points[i].tick < 0) return where + "tick must not be negative";
        if (i && points[i].tick <= points[i - 1].tick) return where + "ticks must increase from point to point";
        for (int a = 0; a < 3; a++) {
            if (!(std::fabs(v.position[a]) <= 65536)) return where + "position is outside the map";
            if (!(std::fabs(v.angles[a]) <= 360)) return where + "angles must be from -360 to 360";
        }
        if (!(v.fov >= kMinFov && v.fov <= kMaxFov)) return where + "fov must be from 1 to 170";
    }
    return "";
}

std::string ToJson(const std::vector<Point> &points) {
    std::string out = "{ \"points\": [";
    auto list = [](const double *v) { return "[" + Format(v[0]) + ", " + Format(v[1]) + ", " + Format(v[2]) + "]"; };
    for (size_t i = 0; i < points.size(); i++) {
        const Point &p = points[i];
        out += std::string(i ? "," : "") + "\n  { \"tick\": " + std::to_string(p.tick) + ", \"position\": " +
               list(p.view.position) + ", \"angles\": " + list(p.view.angles) + ", \"fov\": " + Format(p.view.fov) + " }";
    }
    return out + "\n] }\n";
}

bool FromJson(const std::string &text, std::vector<Point> &points, std::string &error, size_t least) {
    Json json;
    if (!Parser(text).Document(json)) return error = "not valid JSON", false;
    if (json.type != Json::Object || json.items.size() != 1 || json.items[0].first != "points" ||
        json.items[0].second.type != Json::List)
        return error = "must be a JSON object with a list named points", false;
    std::vector<Point> read;
    for (auto &item : json.items[0].second.items) {
        Point point;
        error = ReadPoint(item.second, point);
        if (!error.empty()) return error = "point " + std::to_string(read.size() + 1) + ": " + error, false;
        read.push_back(point);
    }
    if (!(error = Check(read, least)).empty()) return false;
    points = std::move(read);
    return true;
}

} // namespace campath
