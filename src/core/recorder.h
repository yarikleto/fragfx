#pragma once
#include "formats.h"
#include "layers.h"
#include "outputs.h"
#include "sdk.h"
#include "shutter.h"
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
const shutter::Blur &BlurNow();
std::string SetBlur(const shutter::Blur &blur);
outputs::Sound SoundNow();
std::string SetSound(outputs::Sound sound);
const formats::List &FormatsNow();
std::string SetFormats(const formats::List &formats);
void OnTick();

struct Settings {
    int fps = 60;
    int slow = 1;
    outputs::Wanted files;
    shutter::Blur blur;
    outputs::Sound sound = outputs::Sound::Video;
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
bool IsBlurred();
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
