#include "sum.h"

namespace {

enum { kSum, kPicture };

constexpr const char *kAdd = R"(#version 120
varying vec2 at;
uniform sampler2D picture;
uniform float share;
uniform bool isLight;
void main() {
    vec4 color = texture2D(picture, at);
    vec3 light = mix(pow((color.rgb + 0.055) / 1.055, vec3(2.4)), color.rgb / 12.92, vec3(lessThanEqual(color.rgb, vec3(0.04045))));
    gl_FragColor = vec4(isLight ? light : color.rgb, color.a) * share;
}
)";
constexpr const char *kShow = R"(#version 120
varying vec2 at;
uniform sampler2D picture;
uniform bool isLight;
void main() {
    vec4 color = clamp(texture2D(picture, at), 0.0, 1.0);
    vec3 stored = mix(1.055 * pow(color.rgb, vec3(1.0 / 2.4)) - 0.055, color.rgb * 12.92, vec3(lessThanEqual(color.rgb, vec3(0.0031308))));
    gl_FragColor = vec4(isLight ? stored : color.rgb, color.a);
}
)";

void UseTexture(const quad::Drawing &drawing, GLuint texture) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(drawing.Place("picture"), 0);
}

class ReadsBack {
public:
    explicit ReadsBack(GLuint from) : isWindow_(!from) {
        if (!isWindow_) return;
        glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, 0);
        glGetIntegerv(GL_READ_BUFFER, &before_);
        glReadBuffer(GL_BACK);
    }
    ~ReadsBack() {
        if (!isWindow_) return;
        glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, 0);
        glReadBuffer(GLenum(before_));
    }
    ReadsBack(const ReadsBack &) = delete;

private:
    const bool isWindow_;
    GLint before_ = GL_BACK;
};

}

namespace sum {

Sum::~Sum() {
    if (!framebuffers_[0]) return;
    glDeleteFramebuffersEXT(2, framebuffers_);
    glDeleteTextures(2, textures_);
    if (depth_.framebuffer) glDeleteFramebuffersEXT(1, &depth_.framebuffer), glDeleteTextures(1, &depth_.texture);
}

bool Sum::Prepare(int width, int height) {
    if (width == width_ && height == height_) return true;
    if (!framebuffers_[0]) glGenFramebuffersEXT(2, framebuffers_), glGenTextures(2, textures_);
    bool isComplete = true;
    for (const int one : {kSum, kPicture}) {
        glBindTexture(GL_TEXTURE_2D, textures_[one]);
        for (const GLenum side : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, side, GL_NEAREST);
        for (const GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, side, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, one == kSum ? GL_RGBA32F_ARB : GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, nullptr);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers_[one]);
        glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, textures_[one], 0);
        isComplete = isComplete && glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
    }
    width_ = isComplete ? width : 0, height_ = isComplete ? height : 0;
    return isComplete;
}

bool Sum::Add(GLuint from, int width, int height, const shutter::Part &part) {
    static const GLuint program = quad::MakeProgram(kAdd);
    static quad::Target source;
    const framebuffer::KeepState keep;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glActiveTexture(GL_TEXTURE0);
    const bool isReady = program && Prepare(width, height);
    if (isReady) {
        {
            const ReadsBack window(from);
            source.Take(from, width, height, true);
        }
        if (!part.sample && part.isFirstPicture) framebuffer::Fill(framebuffers_[kSum], false);
        const quad::Drawing drawing(program, framebuffers_[kSum], width, height);
        UseTexture(drawing, source.texture);
        glUniform1f(drawing.Place("share"), part.Share());
        glUniform1i(drawing.Place("isLight"), values_ == Values::Light);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendColor(0, 0, 0, part.sample ? 1 : part.isFirstPicture ? 0 : part.trail);
        glBlendFunc(GL_ONE, GL_CONSTANT_ALPHA);
    }
    glPopAttrib();
    return isReady;
}

void Sum::KeepDepth(GLuint from, int width, int height) {
    const framebuffer::KeepState keep;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glActiveTexture(GL_TEXTURE0);
    glDepthMask(true);
    if (Prepare(width, height)) {
        depth_.Take(from, width, height, false);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers_[kPicture]);
        glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, depth_.texture, 0);
    }
    glPopAttrib();
}

GLuint Sum::Picture() {
    static const GLuint program = quad::MakeProgram(kShow);
    const framebuffer::KeepState keep;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glActiveTexture(GL_TEXTURE0);
    {
        const quad::Drawing drawing(program, framebuffers_[kPicture], width_, height_);
        UseTexture(drawing, textures_[kSum]);
        glUniform1i(drawing.Place("isLight"), values_ == Values::Light);
    }
    glPopAttrib();
    return framebuffers_[kPicture];
}

void Copy::Take(GLuint from, int width, int height, const shutter::Part &part) {
    if (part.IsWhole()) copy_.Take(from, width, height);
    else if (sum_.Add(from, width, height, part) && part.IsLast()) copy_.Take(sum_.Picture(), width, height);
}

}
