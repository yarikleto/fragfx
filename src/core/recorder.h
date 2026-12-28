#pragma once
#include "layers.h"
#include "sdk.h"
#include "take.h"
#include <string>
#include <vector>

namespace recorder {

struct Result {
    bool ok = false;
    std::string file, error;
    double seconds = 0;
    unsigned long long frames = 0;
    int width = 0, height = 0;
    int firstTick = 0, lastTick = 0;
    std::vector<take::File> saved;
};

std::string Command(const sdk::CCommand &args);
const looks::Variables &VariablesNow();
std::string SetVariables(const looks::Variables &variables);
void OnTick();

struct Settings {
    int fps = 60;
    int slow = 1;
    std::string preset = "h264";
    int crf = 0;
    std::string speed;
};
bool Begin(const std::string &file, const Settings &settings, bool hold, std::string &error);
bool Ready();
void Trigger();
void Stop();
void Cancel();
bool IsIdle();
const Result &Last();
bool IsRecording();
bool IsStarted();
const layers::List &Layers();
double Seconds();
unsigned long long Pictures();
double PictureSeconds();
void PlayDemoAtStart();
void SetDemoTick(int tick);
double FrameSeconds();

std::string ResolvePath(std::string name);

constexpr int kPrepareFrames = 10;
constexpr int kTriggerFrames = 3;

void OnFrame(void *sdlWindow);
void OnExit();

}
