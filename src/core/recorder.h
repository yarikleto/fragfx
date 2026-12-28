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
    int firstTick = 0, lastTick = 0; // demo ticks of the first and last recorded frame
    std::vector<take::File> saved;   // the video and its layers; after a failure, what there is of them
};

// Main thread only.
std::string Command(const sdk::CCommand &args); // afx_record
const looks::Variables &VariablesNow();         // that recordings set
std::string SetVariables(const looks::Variables &variables); // returns the problem
void OnTick();                                  // every main-loop pass

struct Settings {
    int fps = 60;  // of the video
    int slow = 1;  // how many times slower than the match it is
    std::string preset = "h264";
    int crf = 0;       // for H.264, 1 to 51; 0 for the usual quality
    std::string speed; // of the encoder of H.264; empty for the usual one
};
// Prepares a recording. With hold, it waits in the Ready state for Trigger(); otherwise it starts by itself.
bool Begin(const std::string &file, const Settings &settings, bool hold, std::string &error);
bool Ready();
void Trigger();       // the first frame follows within kTriggerFrames frames
void Stop();          // completes the file; IsIdle() turns true when it is done
void Cancel();        // drops a recording that was not triggered yet
bool IsIdle();
const Result &Last(); // valid while IsIdle()
bool IsRecording();
bool IsStarted();             // from Trigger() until the last frame
const layers::List &Layers(); // that are recorded besides the usual video; empty while IsIdle()
double Seconds();
void PlayDemoAtStart(); // resumes a paused demo with the first frame
void SetDemoTick(int tick);
double FrameSeconds(); // movie time per frame, or 0 when nothing is being recorded

// The full path of a file named by the user. Relative names are in $AFX_OUTPUT_DIR or ~/Movies.
std::string ResolvePath(std::string name);

constexpr int kPrepareFrames = 10; // frames until host_framerate is reliably active
constexpr int kTriggerFrames = 3;

void OnFrame(void *sdlWindow); // just before a frame is presented; may be another thread
void OnExit();                 // the game is closing

} // namespace recorder
