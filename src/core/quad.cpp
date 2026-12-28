#include "quad.h"
#include <utility>

namespace {

constexpr const char *kCorners = R"(#version 120
varying vec2 at;
void main() {
    gl_Position = gl_Vertex;
    at = gl_Vertex.xy * 0.5 + 0.5;
}
)";
}

namespace quad {

GLuint MakeProgram(const char *pixelShader) {
    const GLuint program = glCreateProgram();
    for (const auto &[kind, text] : {std::pair<GLenum, const char *>{GL_VERTEX_SHADER, kCorners}, {GL_FRAGMENT_SHADER, pixelShader}}) {
        const GLuint shader = glCreateShader(kind);
        glShaderSource(shader, 1, &text, nullptr);
        glCompileShader(shader);
        glAttachShader(program, shader);
        glDeleteShader(shader);
    }
    GLint worked = 0;
    glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &worked);
    if (worked) return program;
    glDeleteProgram(program);
    return 0;
}

void Target::Take(GLuint from, int w, int h, bool color) {
    if (!framebuffer) glGenFramebuffersEXT(1, &framebuffer), glGenTextures(1, &texture);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    if (w != width || h != height) {
        width = w, height = h;
        glBindTexture(GL_TEXTURE_2D, texture);
        for (const GLenum side : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, side, color ? GL_LINEAR : GL_NEAREST);
        for (const GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, side, GL_CLAMP_TO_EDGE);
        if (color) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, nullptr);
        else {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
            glTexParameteri(GL_TEXTURE_2D, GL_DEPTH_TEXTURE_MODE, GL_LUMINANCE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8_EXT, w, h, 0, GL_DEPTH_STENCIL_EXT, GL_UNSIGNED_INT_24_8_EXT, nullptr);
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
        }
        glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, color ? GL_COLOR_ATTACHMENT0_EXT : GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, texture, 0);
    }
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, from);
    glBlitFramebufferEXT(0, 0, w, h, 0, 0, w, h, color ? GL_COLOR_BUFFER_BIT : GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}

Drawing::Drawing(GLuint program, GLuint into, int width, int height) : program_(program) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &before_);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, into);
    glViewport(0, 0, width, height);
    for (const GLenum state : {GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_ALPHA_TEST, GL_STENCIL_TEST}) glDisable(state);
    for (GLenum plane = 0; plane < 6; plane++) glDisable(GL_CLIP_PLANE0 + plane);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glUseProgram(program);
}

Drawing::~Drawing() {
    glBegin(GL_TRIANGLES);
    glVertex2f(-1, -1), glVertex2f(3, -1), glVertex2f(-1, 3);
    glEnd();
    glUseProgram(GLuint(before_));
    glPopAttrib();
}

}
