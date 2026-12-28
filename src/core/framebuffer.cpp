#include "framebuffer.h"
#include <algorithm>
#include <cstring>

namespace {

GLuint Get(GLenum name) {
    GLint value = 0;
    glGetIntegerv(name, &value);
    return GLuint(value);
}

void Transfer(GLuint from, GLuint into, int width, int height, GLbitfield what) {
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, from);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, into);
    glBlitFramebufferEXT(0, 0, width, height, 0, 0, width, height, what, GL_NEAREST);
}

}

namespace framebuffer {

KeepState::KeepState()
    : draw_(Get(GL_DRAW_FRAMEBUFFER_BINDING_EXT)), read_(Get(GL_READ_FRAMEBUFFER_BINDING_EXT)), picture_(Get(GL_RENDERBUFFER_BINDING_EXT)),
      pack_(Get(GL_PIXEL_PACK_BUFFER_BINDING)), unpack_(Get(GL_PIXEL_UNPACK_BUFFER_BINDING)), srgb_(glIsEnabled(GL_FRAMEBUFFER_SRGB_EXT)) {
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_SCISSOR_BIT | GL_TEXTURE_BIT);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB_EXT);
    glColorMask(true, true, true, true);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    for (GLenum side : {GL_PACK_ALIGNMENT, GL_UNPACK_ALIGNMENT}) glPixelStorei(side, 4);
    for (GLenum side : {GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS, GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS})
        glPixelStorei(side, 0);
}

KeepState::~KeepState() {
    glPopClientAttrib();
    glPopAttrib();
    if (srgb_) glEnable(GL_FRAMEBUFFER_SRGB_EXT);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pack_);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack_);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, picture_);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, draw_);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, read_);
}

GLuint Current() { return Get(GL_DRAW_FRAMEBUFFER_BINDING_EXT); }

bool Copy::Take(GLuint from, int width, int height, bool reads) {
    KeepState keep;
    while (glGetError()) {}
    const bool color = kind_ == Color;
    if (!framebuffer_) {
        glGenFramebuffersEXT(1, &framebuffer_);
        glGenRenderbuffersEXT(1, &picture_);
        glGenBuffers(1, &buffer_);
    }
    if (width != width_ || height != height_) {
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, picture_);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, color ? GL_RGBA8 : GL_DEPTH24_STENCIL8_EXT, width, height);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer_);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, color ? GL_COLOR_ATTACHMENT0_EXT : GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, picture_);
        if (!color) {
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer_);
        glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr(width) * height * 4, nullptr, GL_STREAM_READ);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        width_ = width, height_ = height;
    }
    Transfer(from, framebuffer_, width, height, color ? GL_COLOR_BUFFER_BIT : GL_DEPTH_BUFFER_BIT);
    if (!reads) return glGetError() == GL_NO_ERROR;
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, framebuffer_);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer_);
    glReadPixels(0, 0, width, height, color ? GL_BGRA : GL_DEPTH_COMPONENT, color ? GL_UNSIGNED_INT_8_8_8_8_REV : GL_FLOAT, nullptr);
    return glGetError() == GL_NO_ERROR;
}

template <typename T> bool Copy::ReadRows(std::vector<T> &out, size_t each) {
    KeepState keep;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer_);
    const auto *rows = static_cast<const T *>(glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY));
    if (!rows) return false;
    const size_t row = size_t(width_) * each, count = size_t(height_);
    out.resize(row * count);
    for (size_t y = 0; y < count; y++) memcpy(&out[y * row], rows + (count - 1 - y) * row, row * sizeof(T));
    return glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
}
bool Copy::Read(std::vector<uint8_t> &bgra) { return ReadRows(bgra, 4); }
bool Copy::Read(std::vector<float> &depth) { return ReadRows(depth, 1); }

void Copy::PutBack(GLuint into) {
    KeepState keep;
    Transfer(framebuffer_, into, width_, height_, GL_COLOR_BUFFER_BIT);
}

void Put(GLuint from, GLuint into, int width, int height) {
    KeepState keep;
    Transfer(from, into, width, height, GL_COLOR_BUFFER_BIT);
}

void Fill(GLuint framebuffer, bool white) {
    KeepState keep;
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, framebuffer);
    glClearColor(white, white, white, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

void ShowPicking(int width, int height, bool middle) {
    KeepState keep;
    glPushAttrib(GL_SCISSOR_BIT | GL_COLOR_BUFFER_BIT);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, 0);
    glDrawBuffer(GL_BACK);
    glEnable(GL_SCISSOR_TEST);
    glColorMask(true, true, true, false);
    glClearColor(1, 0.65f, 0.15f, 1);
    auto fill = [](int x, int y, int w, int h) { glScissor(x, y, w, h), glClear(GL_COLOR_BUFFER_BIT); };
    const int thick = std::max(3, height / 180), arm = thick * 5;
    fill(0, 0, width, thick), fill(0, height - thick, width, thick), fill(0, 0, thick, height), fill(width - thick, 0, thick, height);
    if (middle) fill(width / 2 - arm, height / 2 - thick / 2, arm * 2, thick), fill(width / 2 - thick / 2, height / 2 - arm, thick, arm * 2);
    glPopAttrib();
}

void Show(const std::vector<uint8_t> &bgra, int width, int height, GLuint into, int intoWidth, int intoHeight) {
    static GLuint framebuffer = 0, texture = 0;
    static std::vector<uint8_t> turned;
    KeepState keep;
    const uint8_t *rows = bgra.data();
    if (into) {
        const size_t row = size_t(width) * 4, count = size_t(height);
        turned.resize(row * count);
        for (size_t y = 0; y < count; y++) memcpy(&turned[y * row], &bgra[(count - 1 - y) * row], row);
        rows = turned.data();
    }
    if (!framebuffer) glGenFramebuffersEXT(1, &framebuffer), glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, rows);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, framebuffer);
    glFramebufferTexture2DEXT(GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, into);
    if (!into) glDrawBuffer(GL_BACK);
    glBlitFramebufferEXT(0, 0, width, height, 0, 0, intoWidth, intoHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

}
