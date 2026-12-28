#pragma once
#include "campath.h"
#include <string>
#include <vector>

namespace flight {

enum Key {
    kForward, kBack, kLeft, kRight, kUp, kDown,
    kLookUp, kLookDown, kLookLeft, kLookRight,
    kRollLeft, kRollRight, kZoomIn, kZoomOut,
    kKeys
};

struct Setting {
    const char *name;
    double usual, least, most;
    const char *choices[2];
};

enum SettingId {
    kSmooth, kSmoothMove, kSmoothTurn, kSmoothZoom,
    kKeySpeed, kMouseSpeed,
    kKeyFirst,
    kMouseTurn = kKeyFirst + kKeys, kMouseLook,
    kMouseButtons, kMouseForward, kMouseBack, kMouseLeft, kMouseRight, kMouseUp, kMouseDown,
    kWheel, kMouseZoomIn, kMouseZoomOut, kWheelStep, kTurnWithTilt,
    kSettings
};
extern const Setting kTable[kSettings];

struct Held {
    bool keys[kKeys] = {};
    bool fast = false, leftButton = false, rightButton = false;
};

class Camera {
public:
    Camera();
    const campath::View &Shown() const { return shown_; }
    double Speed() const { return speed_; }
    void SetSpeed(double speed);
    void Put(const campath::View &view);
    const campath::View &Aim() const { return aim_; }
    void AimAt(const campath::View &view);

    void Fly(const Held &held, double seconds);
    void Mouse(const Held &held, int x, int y, double sensitivity);
    void Wheel(const Held &held, int steps);

    std::string Set(const std::string &name, const std::string &value);
    void SetUsual();
    std::string Value(int setting) const;
    bool IsUsual(int setting) const { return values_[setting] == kTable[setting].usual; }

private:
    void Turn(double pitch, double yaw);
    void Zoom(double degrees);
    void Move(double ahead, double right, double up, double distance);
    void Glide(double seconds);

    campath::View aim_, shown_;
    double speed_ = 400;
    double values_[kSettings];
};

}
