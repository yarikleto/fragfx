// Copies of pictures that the game draws. Everything of the game's own drawing state stays as it is.
#pragma once
#include "opengl.h"
#include <cstdint>
#include <vector>

namespace framebuffer {

GLuint Current(); // that the game draws into

// The game's own picture has its top row first. What is read here has the bottom row first, as in a window.
class Copy {
public:
    enum Kind { Color, Depth };
    explicit Copy(Kind kind = Color) : kind_(kind) {}
    // Only begins: the game can draw on, and Read() waits for the result.
    bool Take(GLuint from, int width, int height);
    bool Read(std::vector<uint8_t> &bgra);
    bool Read(std::vector<float> &depth); // from 0 to 1
    void PutBack(GLuint into);

private:
    template <typename T> bool ReadRows(std::vector<T> &out, size_t each);
    Kind kind_;
    GLuint framebuffer_ = 0, picture_ = 0, buffer_ = 0;
    int width_ = 0, height_ = 0;
};

void Fill(GLuint framebuffer, bool white);
// Shows a picture with the bottom row first. Framebuffer 0 is the window, all others have the top row first.
void Show(const std::vector<uint8_t> &bgra, int width, int height, GLuint into, int intoWidth, int intoHeight);

} // namespace framebuffer
