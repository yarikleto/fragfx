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
int PathDemo(); // the length in ticks of the demo in which the path was changed last, or 0
void SetPath(campath::Path path);
std::string PlayPath(); // returns the problem
void ShowPoint(size_t index);
void StopPath();

const flight::Camera &Flight();
int FlightVersion(); // changes with its settings
// Names and values in turn. All others, and those that are not possible, get their usual value.
std::string SetFlight(const std::vector<std::string> &settings); // returns the last problem
// Each map has its own stored views.
const std::string &Map(); // the last one that was loaded
const pathfile::Views &Views();
int ViewsVersion(); // changes with the views and with the map
void SetViews(const std::string &map, pathfile::Views views);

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
