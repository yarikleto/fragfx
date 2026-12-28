#pragma once
#include "opengl.h"

namespace painting {

struct Paint {
    float color[4] = {0, 0, 0, 0};
    float tint[4] = {1, 1, 1, 1};
};

struct Question {
    int x, y;
    GLuint picture;
    void (*touched)(float depth);
};

bool Hook();
void Use(const Paint *paint);
void Ask(const Question *question);
void Rest();

}
