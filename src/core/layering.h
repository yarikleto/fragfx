// The layers of the user: which there are, which are seen in the game's window, and what the game has to draw for them.
#pragma once
#include "layers.h"
#include "sdk.h"
#include <string>

namespace layering {

// Main thread only.
const layers::List &Now();
bool Set(const layers::List &list, std::string &error);
int Version();                 // changes with the list and with what is shown
const std::string &Shown();    // the name of a layer, "all" or "none"
bool Show(const std::string &name, std::string &error);

void OnTick(); // every main-loop pass, after everything that can begin or end a recording
void OnFrame(void *sdlWindow); // just before a frame is presented, after the recorder
std::string Command(const sdk::CCommand &args); // afx_layer

} // namespace layering
