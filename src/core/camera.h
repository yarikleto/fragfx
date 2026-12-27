// Free camera and camera paths in the running game.
#pragma once
#include "campath.h"
#include "flight.h"
#include "pathdraw.h"
#include "pathfile.h"
#include "sdk.h"
#include <string>
#include <vector>

namespace camera {
// All functions: main thread only.
bool Init(); // once the game is loaded
void OnTick();
// Takes an SDL 2 event. Returns true if it was for the camera and the game must not see it.
bool OnEvent(const void *sdlEvent);

bool Play(const campath::Path &path, std::string &error); // follows a path until Off()
bool Playing();                                           // the path is shown, with players' bodies
void Off();

const campath::Path &Path();
int PathVersion();
void SetPath(campath::Path path);
std::string PlayPath(); // returns the problem
void ShowPoint(size_t index);
void StopPath();

const flight::Camera &Flight();
int FlightVersion(); // changes with its settings
// Names and values in turn. All others get their usual value.
std::string SetFlight(const std::vector<std::string> &settings); // returns the problem
const pathfile::Views &Views();
int ViewsVersion();
void SetViews(pathfile::Views views);

struct Status {
    const char *mode; // "off", "free" or "path"
    campath::View view;
    double speed;
    pathdraw::Choice drawing;
};
Status GetStatus();

std::string Command(const sdk::CCommand &args);     // afx_cam
std::string PathCommand(const sdk::CCommand &args); // afx_path
} // namespace camera
