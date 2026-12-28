#pragma once
#include "framebuffer.h"
#include "opengl.h"
#include "quad.h"
#include "shutter.h"

namespace sum {

enum class Values { Light, Stored };

class Sum {
public:
    explicit Sum(Values values = Values::Light) : values_(values) {}
    ~Sum();
    Sum(const Sum &) = delete;
    bool Add(GLuint from, int width, int height, const shutter::Part &part);
    void KeepDepth(GLuint from, int width, int height);
    GLuint Picture();

private:
    bool Prepare(int width, int height);
    Values values_;
    GLuint framebuffers_[2] = {}, textures_[2] = {};
    int width_ = 0, height_ = 0;
    quad::Target depth_;
};

class Copy {
public:
    explicit Copy(Values values = Values::Light) : sum_(values) {}
    void Take(GLuint from, int width, int height, const shutter::Part &part);
    void KeepDepth(GLuint from, int width, int height) { sum_.KeepDepth(from, width, height); }
    GLuint Picture() { return sum_.Picture(); }
    bool Read(std::vector<uint8_t> &bgra) { return copy_.Read(bgra); }

private:
    Sum sum_;
    framebuffer::Copy copy_;
};

}
