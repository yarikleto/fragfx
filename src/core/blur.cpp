#include "blur.h"
#include "framebuffer.h"
#include <utility>

namespace {

constexpr const char *kCorners = R"(#version 120
varying vec2 at;
void main() {
    gl_Position = gl_Vertex;
    at = gl_Vertex.xy * 0.5 + 0.5;
}
)";
// The held weapon is drawn into the first tenth of the depth.
constexpr const char *kBlur = R"(#version 120
#extension GL_ARB_shader_texture_lod : enable
varying vec2 at;
uniform sampler2D picture, depth;
uniform vec2 pixel, range;
uniform vec4 limits;
uniform float most;
const int kSamples = 90;
float Distance(vec2 place) {
    float z = texture2DLod(depth, place, 0.0).x;
    if (z < 0.1) z *= 10.0;
    return range.x * range.y / (range.y - z * (range.y - range.x));
}
float Size(float far) {
    float before = (limits.y - far) / max(limits.y - limits.x, 0.001), behind = (far - limits.z) / max(limits.w - limits.z, 0.001);
    return clamp(max(before, behind), 0.0, 1.0) * most;
}
void main() {
    float here = Distance(at), size = Size(here), all = 1.0;
    vec3 sum = pow(texture2DLod(picture, at, 0.0).rgb, vec3(2.2));
    for (int i = 1; i < kSamples; i++) {
        float way = sqrt(float(i) / float(kSamples)) * most, turn = float(i) * 2.39996323;
        vec2 place = at + way * vec2(cos(turn), sin(turn)) * pixel;
        float there = Distance(place), reach = Size(there);
        if (there > here) reach = min(reach, size);
        float share = clamp(reach - way + 1.0, 0.0, 1.0) * min(reach, 1.0); // sharp things stay out of it
        sum += pow(texture2DLod(picture, place, 0.0).rgb, vec3(2.2)) * share;
        all += share;
    }
    gl_FragColor = vec4(pow(sum / all, vec3(1.0 / 2.2)), 1.0);
}
)";
constexpr double kSizeForHeight = 0.004; // so that every size of the picture looks the same

GLuint MakeProgram() {
    const GLuint program = glCreateProgram();
    for (const auto &[kind, text] : {std::pair<GLenum, const char *>{GL_VERTEX_SHADER, kCorners}, {GL_FRAGMENT_SHADER, kBlur}}) {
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

// A texture that a picture of the game can be copied into.
struct Target {
    GLuint framebuffer = 0, texture = 0;
    int width = 0, height = 0;

    void Take(GLuint from, int w, int h, bool color) {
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
                // Without both, the framebuffer counts as incomplete, and nothing is copied.
                glDrawBuffer(GL_NONE);
                glReadBuffer(GL_NONE);
            }
            glFramebufferTexture2DEXT(GL_DRAW_FRAMEBUFFER_EXT, color ? GL_COLOR_ATTACHMENT0_EXT : GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, texture, 0);
        }
        glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, from);
        glBlitFramebufferEXT(0, 0, w, h, 0, 0, w, h, color ? GL_COLOR_BUFFER_BIT : GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
};

} // namespace

namespace blur {

bool Draw(GLuint picture, int width, int height, double nearest, double farthest, const looks::Look &look) {
    static const GLuint program = MakeProgram();
    static Target color, depth;
    if (!program) return false;
    framebuffer::KeepState keep;
    GLint before = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &before);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDepthMask(true);
    glActiveTexture(GL_TEXTURE1);
    depth.Take(picture, width, height, false);
    glBindTexture(GL_TEXTURE_2D, depth.texture);
    glActiveTexture(GL_TEXTURE0);
    color.Take(picture, width, height, true);
    glBindTexture(GL_TEXTURE_2D, color.texture);

    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, picture);
    glViewport(0, 0, width, height);
    for (const GLenum state : {GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_ALPHA_TEST, GL_STENCIL_TEST}) glDisable(state);
    for (GLenum plane = 0; plane < 6; plane++) glDisable(GL_CLIP_PLANE0 + plane);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glUseProgram(program);
    auto place = [&](const char *name) { return glGetUniformLocation(program, name); };
    glUniform1i(place("picture"), 0);
    glUniform1i(place("depth"), 1);
    glUniform2f(place("pixel"), 1.0f / float(width), 1.0f / float(height));
    glUniform2f(place("range"), float(nearest), float(farthest));
    glUniform4f(place("limits"), float(look.blurredUntil), float(look.sharpFrom), float(look.sharpTo), float(look.blurredFrom));
    glUniform1f(place("most"), float(look.blurSize * height * kSizeForHeight));
    glBegin(GL_TRIANGLES);
    glVertex2f(-1, -1), glVertex2f(3, -1), glVertex2f(-1, 3);
    glEnd();
    glUseProgram(GLuint(before));
    glPopAttrib();
    return true;
}

} // namespace blur
