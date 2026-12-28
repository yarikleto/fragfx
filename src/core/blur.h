#pragma once
#include "looks.h"
#include "opengl.h"

namespace blur {
bool Draw(GLuint picture, int width, int height, double nearest, double farthest, const looks::Look &look);
}
