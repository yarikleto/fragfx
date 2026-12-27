// Draws lines over the finished picture, so that they are seen in the game's window and never in a recording.
#pragma once
#include "pathdraw.h"
#include <vector>

namespace overlay {

double Aspect(); // of the picture shown last
// The lines that belong to the view the game is about to draw. Main thread, once for every view while there is
// something to show.
void Push(std::vector<pathdraw::Line> lines);
void Clear();
void OnFrame(void *sdlWindow); // just before a frame is presented, after the recorder; may be another thread

} // namespace overlay
