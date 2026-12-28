// Changes colors of what the game draws with a second version of its shaders, and tells what touches a pixel.
#pragma once
#include "opengl.h"

namespace painting {

struct Paint {
    float color[4] = {0, 0, 0, 0}; // the last one: how much of it
    float tint[4] = {1, 1, 1, 1};  // the last one: opacity
};

struct Question {
    int x, y; // counted from the first row of the picture
    GLuint picture;
    void (*touched)(float depth); // the last drawing did, and this is the depth now
};

// Main thread only. All of it counts for the calling thread.
bool Hook(); // False if this game version does not allow it.
void Use(const Paint *paint); // for what is drawn from now on; nullptr: as usual. Stays the caller's.
void Ask(const Question *question);
void Rest(); // until the next Use, the game's shaders are not followed

} // namespace painting
