#pragma once
#include "pathdraw.h"
#include <vector>

namespace overlay {

double Aspect();
void Push(std::vector<pathdraw::Line> lines);
void Clear();
void OnFrame(void *sdlWindow);

}
