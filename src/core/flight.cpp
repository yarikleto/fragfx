#include "flight.h"
#include "rotation.h"
#include "text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace flight {
namespace {

using campath::View;

constexpr double kFastFactor = 4, kMaxPitch = 89, kDegreesPerCount = 0.022;
constexpr double kMinSpeed = 10, kMaxSpeed = 5000;
constexpr double kSecondsPerCount = 0.005; // how long a key flies as far as one step of the mouse with a button held

double Clamp(double v, double low, double high) { return std::max(low, std::min(high, v)); }

// How much of the way is left after some time, if half of it takes `half` seconds.
double Left(double seconds, double half) { return half > 0 ? std::exp2(-seconds / half) : 0; }

double Size(double fov) { return std::tan(fov * M_PI / 360); }

} // namespace

#define NUMBER(name, usual, least, most) {name, usual, least, most, {nullptr, nullptr}}
const Setting kTable[kSettings] = {
    {"smooth", 0, 0, 1, {"off", "on"}},
    NUMBER("smooth-move", 0.5, 0, 10),
    NUMBER("smooth-turn", 0.5, 0, 10),
    NUMBER("smooth-zoom", 0.5, 0, 10),
    NUMBER("keys", 1, 0, 100),
    NUMBER("mouse", 1, 0, 100),
    NUMBER("key-forward", 1, 0, 100),
    NUMBER("key-back", 1, 0, 100),
    NUMBER("key-left", 1, 0, 100),
    NUMBER("key-right", 1, 0, 100),
    NUMBER("key-up", 1, 0, 100),
    NUMBER("key-down", 1, 0, 100),
    NUMBER("key-look-up", 90, 0, 3600),
    NUMBER("key-look-down", 90, 0, 3600),
    NUMBER("key-look-left", 90, 0, 3600),
    NUMBER("key-look-right", 90, 0, 3600),
    NUMBER("key-roll-left", 45, 0, 3600),
    NUMBER("key-roll-right", 45, 0, 3600),
    NUMBER("key-zoom-in", 40, 0, 1000),
    NUMBER("key-zoom-out", 40, 0, 1000),
    NUMBER("mouse-turn", 1, -100, 100),
    NUMBER("mouse-look", 1, -100, 100),
    {"mouse-buttons", 0, 0, 1, {"off", "on"}},
    NUMBER("mouse-forward", 1, 0, 100),
    NUMBER("mouse-back", 1, 0, 100),
    NUMBER("mouse-left", 1, 0, 100),
    NUMBER("mouse-right", 1, 0, 100),
    NUMBER("mouse-up", 1, 0, 100),
    NUMBER("mouse-down", 1, 0, 100),
    {"wheel", 0, 0, 1, {"speed", "zoom"}},
    NUMBER("mouse-zoom-in", 5, 0, 90),
    NUMBER("mouse-zoom-out", 5, 0, 90),
    NUMBER("wheel-step", 1.15, 1, 8),
    {"turn-with-tilt", 0, 0, 1, {"off", "on"}},
};
#undef NUMBER

Camera::Camera() { SetUsual(); }

void Camera::SetSpeed(double speed) { speed_ = Clamp(speed, kMinSpeed, kMaxSpeed); }
void Camera::Put(const View &view) { aim_ = shown_ = view; }

void Camera::AimAt(const View &view) {
    aim_ = view;
    if (!values_[kSmooth]) shown_ = aim_;
}

void Camera::SetUsual() {
    for (int i = 0; i < kSettings; i++) values_[i] = kTable[i].usual;
}

std::string Camera::Value(int setting) const {
    const Setting &s = kTable[setting];
    if (s.choices[0]) return s.choices[int(values_[setting])];
    char text[32];
    snprintf(text, sizeof text, "%.10g", values_[setting]);
    std::replace(text, text + sizeof text, ',', '.'); // the game may have set another decimal separator
    return text;
}

std::string Camera::Set(const std::string &name, const std::string &value) {
    if (name == "smooth-time") {
        for (const char *part : {"smooth-move", "smooth-turn", "smooth-zoom"})
            if (const std::string problem = Set(part, value); !problem.empty()) return problem;
        return "";
    }
    const Setting *s = std::find_if(kTable, kTable + kSettings, [&](const Setting &t) { return name == t.name; });
    if (s == kTable + kSettings) return "there is no setting " + name + ". afx_cam set shows all.";
    double number = s->usual;
    if (value != "default" && s->choices[0]) {
        if (value != s->choices[0] && value != s->choices[1])
            return name + " must be " + s->choices[0] + ", " + s->choices[1] + " or default.";
        number = value == s->choices[1];
    } else if (value != "default" && (!text::ReadNumber(value, number) || number < s->least || number > s->most)) {
        char limits[80];
        snprintf(limits, sizeof limits, " must be a number from %g to %g, or default.", s->least, s->most);
        return name + limits;
    }
    values_[s - kTable] = number;
    if (!values_[kSmooth]) shown_ = aim_;
    return "";
}

void Camera::Turn(double pitch, double yaw) {
    if (values_[kTurnWithTilt]) {
        const double turn[] = {pitch, yaw, 0};
        rotation::ToAngles(rotation::FromAngles(aim_.angles) * rotation::FromAngles(turn), aim_.angles);
        return;
    }
    aim_.angles[0] = Clamp(aim_.angles[0] + pitch, -kMaxPitch, kMaxPitch);
    aim_.angles[1] = std::remainder(aim_.angles[1] + yaw, 360);
}

void Camera::Zoom(double degrees) { aim_.fov = Clamp(aim_.fov + degrees, campath::kMinFov, campath::kMaxFov); }

void Camera::Move(double ahead, double right, double up, double distance) {
    const double pitch = aim_.angles[0] * M_PI / 180, yaw = aim_.angles[1] * M_PI / 180;
    const double move[3] = {ahead * std::cos(pitch) * std::cos(yaw) + right * std::sin(yaw),
                            ahead * std::cos(pitch) * std::sin(yaw) - right * std::cos(yaw), up - ahead * std::sin(pitch)};
    for (int i = 0; i < 3; i++) aim_.position[i] += move[i] * distance;
}

void Camera::Fly(const Held &held, double seconds) {
    const double keys = values_[kKeySpeed];
    auto pressed = [&](Key plus, Key minus) { return double(held.keys[plus]) - double(held.keys[minus]); };
    auto speed = [&](Key plus, Key minus) {
        return keys * (held.keys[plus] * values_[kKeyFirst + plus] - held.keys[minus] * values_[kKeyFirst + minus]);
    };
    // Two keys together do not fly faster than one.
    const double ahead = pressed(kForward, kBack), right = pressed(kRight, kLeft), up = pressed(kUp, kDown);
    const double pitch = aim_.angles[0] * M_PI / 180;
    const double level = ahead * std::cos(pitch), climb = up - ahead * std::sin(pitch);
    const double length = std::sqrt(level * level + right * right + climb * climb);
    if (length > 0.01)
        Move(speed(kForward, kBack), speed(kRight, kLeft), speed(kUp, kDown), speed_ * (held.fast ? kFastFactor : 1) * seconds / length);
    const double lookDown = speed(kLookDown, kLookUp) * seconds, turnLeft = speed(kLookLeft, kLookRight) * seconds;
    if (lookDown != 0 || turnLeft != 0) Turn(lookDown, turnLeft);
    aim_.angles[2] = std::remainder(aim_.angles[2] + speed(kRollRight, kRollLeft) * seconds, 360);
    Zoom(speed(kZoomOut, kZoomIn) * seconds);
    Glide(seconds);
}

void Camera::Glide(double seconds) {
    if (!values_[kSmooth]) {
        shown_ = aim_;
        return;
    }
    const double move = Left(seconds, values_[kSmoothMove]), turn = Left(seconds, values_[kSmoothTurn]), zoom = Left(seconds, values_[kSmoothZoom]);
    for (int i = 0; i < 3; i++) shown_.position[i] = aim_.position[i] + (shown_.position[i] - aim_.position[i]) * move;
    const rotation::Quat target = rotation::FromAngles(aim_.angles);
    rotation::ToAngles(target * rotation::Exp(rotation::Log(target.Inverse() * rotation::FromAngles(shown_.angles)) * turn), shown_.angles);
    // By the size of the picture, so that zooming in feels as fast as zooming out.
    shown_.fov = 360 / M_PI * std::atan(Size(aim_.fov) + (Size(shown_.fov) - Size(aim_.fov)) * zoom);
    for (int i = 0; i < 3; i++) {
        if (std::fabs(aim_.position[i] - shown_.position[i]) < 1e-4) shown_.position[i] = aim_.position[i];
    }
}

void Camera::Mouse(const Held &held, int x, int y, double sensitivity) {
    const double speed = values_[kMouseSpeed];
    if (values_[kMouseButtons] && (held.leftButton || held.rightButton)) {
        const double right = x * (x > 0 ? values_[kMouseRight] : values_[kMouseLeft]);
        const double ahead = held.leftButton ? -y * (y < 0 ? values_[kMouseForward] : values_[kMouseBack]) : 0;
        const double up = held.rightButton ? -y * (y < 0 ? values_[kMouseUp] : values_[kMouseDown]) : 0;
        Move(ahead, right, up, speed * speed_ * (held.fast ? kFastFactor : 1) * kSecondsPerCount);
    } else {
        const double degrees = kDegreesPerCount * sensitivity * std::min(1.0, aim_.fov / 90) * speed;
        Turn(y * degrees * values_[kMouseLook], -x * degrees * values_[kMouseTurn]);
    }
    if (!values_[kSmooth]) shown_ = aim_;
}

void Camera::Wheel(const Held &held, int steps) {
    steps = std::max(-5, std::min(5, steps));
    if (!values_[kWheel] || held.fast) return SetSpeed(speed_ * std::pow(values_[kWheelStep], steps));
    Zoom(-steps * values_[kMouseSpeed] * values_[steps > 0 ? kMouseZoomIn : kMouseZoomOut]);
    if (!values_[kSmooth]) shown_ = aim_;
}

} // namespace flight
