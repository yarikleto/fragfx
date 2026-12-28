#pragma once
#include "opengl.h"
#include <cstdint>
#include <vector>

namespace framebuffer {

GLuint Current();

class KeepState {
public:
    KeepState();
    ~KeepState();
    KeepState(const KeepState &) = delete;

private:
    GLuint draw_, read_, picture_, pack_, unpack_;
    bool srgb_;
};

class Copy {
public:
    enum Kind { Color, Depth };
    explicit Copy(Kind kind = Color) : kind_(kind) {}
    bool Take(GLuint from, int width, int height, bool reads = true);
    bool Read(std::vector<uint8_t> &bgra);
    bool Read(std::vector<float> &depth);
    void PutBack(GLuint into);

private:
    template <typename T> bool ReadRows(std::vector<T> &out, size_t each);
    Kind kind_;
    GLuint framebuffer_ = 0, picture_ = 0, buffer_ = 0;
    int width_ = 0, height_ = 0;
};

void Put(GLuint from, GLuint into, int width, int height);
void Fill(GLuint framebuffer, bool white);
void ShowPicking(int width, int height, bool middle);
void Show(const std::vector<uint8_t> &bgra, int width, int height, GLuint into, int intoWidth, int intoHeight);

}
