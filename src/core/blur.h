// Blurs what is near or far, like a camera.
#pragma once
#include "looks.h"
#include "opengl.h"

namespace blur {
// Changes the picture, which must have its distances. `nearest` and `farthest` are what the game draws.
bool Draw(GLuint picture, int width, int height, double nearest, double farthest, const looks::Look &look);
} // namespace blur
