// Free camera and camera paths in the running game.
#pragma once
#include "campath.h"
#include "sdk.h"
#include <string>
#include <vector>

namespace camera {
// All functions: main thread only.
bool Init(); // once the game is loaded
void OnTick();
// Takes an SDL 2 event. Returns true if it was for the camera and the game must not see it.
bool OnEvent(const void *sdlEvent);

bool Play(const std::vector<campath::Point> &points, std::string &error); // follows a path until Off()
bool Playing();                                                           // the path is shown, with players' bodies
void Off();

const std::vector<campath::Point> &Path();
int PathVersion();
void SetPath(std::vector<campath::Point> points);
std::string PlayPath(); // returns the problem
void ShowPoint(size_t index);
void StopPath();

struct Status {
    const char *mode; // "off", "free" or "path"
    campath::View view;
    double speed;
};
Status GetStatus();

std::string Command(const sdk::CCommand &args);     // afx_cam
std::string PathCommand(const sdk::CCommand &args); // afx_path
} // namespace camera
