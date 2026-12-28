// Copies of pictures that the game draws. Everything of the game's own drawing state stays as it is.
#pragma once
#include "opengl.h"
#include <cstdint>
#include <vector>

namespace framebuffer {

GLuint Current(); // that the game draws into

// While it exists, pictures can be copied. Then the game goes on as if nothing had been changed.
class KeepState {
public:
    KeepState();
    ~KeepState();
    KeepState(const KeepState &) = delete;

private:
    GLuint draw_, read_, picture_, pack_, unpack_;
    bool srgb_;
};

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
// A frame around the window, and a cross in its middle if a click counts there.
void ShowPicking(int width, int height, bool middle);
// Shows a picture with the bottom row first. Framebuffer 0 is the window, all others have the top row first.
void Show(const std::vector<uint8_t> &bgra, int width, int height, GLuint into, int intoWidth, int intoHeight);

} // namespace framebuffer
