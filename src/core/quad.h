#pragma once
#include "opengl.h"

namespace quad {

GLuint MakeProgram(const char *pixelShader);

struct Target {
    GLuint framebuffer = 0, texture = 0;
    int width = 0, height = 0;
    void Take(GLuint from, int w, int h, bool color);
};

class Drawing {
public:
    Drawing(GLuint program, GLuint into, int width, int height);
    ~Drawing();
    Drawing(const Drawing &) = delete;
    GLint Place(const char *name) const { return glGetUniformLocation(program_, name); }

private:
    GLuint program_;
    GLint before_ = 0;
};

}
