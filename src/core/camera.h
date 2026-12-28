#pragma once
#include "campath.h"
#include "flight.h"
#include "pathdraw.h"
#include "pathfile.h"
#include "sdk.h"
#include <string>
#include <vector>

namespace camera {
bool Init();
void OnTick();
bool OnEvent(const void *sdlEvent);

bool Play(const campath::Path &path, std::string &error);
bool Playing();
void Off();

const campath::Path &Path();
int PathVersion();
int PathDemo();
void SetPath(campath::Path path);
std::string PlayPath();
void ShowPoint(size_t index);
void StopPath();

const flight::Camera &Flight();
int FlightVersion();
std::string SetFlight(const std::vector<std::string> &settings);
const std::string &Map();
const pathfile::Views &Views();
int ViewsVersion();
void SetViews(const std::string &map, pathfile::Views views);

struct Status {
    const char *mode;
    campath::View view;
    double speed;
    pathdraw::Choice drawing;
};
Status GetStatus();

std::string Command(const sdk::CCommand &args);
std::string PathCommand(const sdk::CCommand &args);
}
