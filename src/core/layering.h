// The layers of the user: which there are, which are seen in the game's window, and what the game has to draw for them.
#pragma once
#include "layers.h"
#include "passes.h"
#include "sdk.h"
#include <string>
#include <vector>

namespace layering {

// Main thread only.
const layers::List &Now();
enum class From { User, Before };
// Materials can belong to a map. What is From::Before, such as the last start, may name one that is not here now.
bool Set(const layers::List &list, std::string &error, From from = From::User);
const std::string &Shown();    // the name of a layer, "all" or "none"
bool Show(const std::string &name, std::string &error);

// What the shown layer has at a place of the picture, in percent from the left and from the top.
bool Pick(double across, double down, std::string &error);
struct Picked {
    int id = 0; // grows with each answer
    std::vector<passes::Hit> hits; // from front to back
};
const Picked &LastPicked();
// Waits for a click in the game's window and picks there. Esc ends it.
bool WaitForClick(bool on, std::string &error);
bool WaitsForClick(); // or for its answer
bool OnEvent(const void *sdlEvent); // true: the event is kept from the game

void OnTick(); // every main-loop pass, after everything that can begin or end a recording
void OnFrame(void *sdlWindow); // just before a frame is presented, after the recorder
std::string Command(const sdk::CCommand &args); // afx_layer

} // namespace layering
