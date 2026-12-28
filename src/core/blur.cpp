#include "blur.h"
#include "framebuffer.h"
#include "quad.h"

namespace {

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
        float share = clamp(reach - way + 1.0, 0.0, 1.0) * min(reach, 1.0);
        sum += pow(texture2DLod(picture, place, 0.0).rgb, vec3(2.2)) * share;
        all += share;
    }
    gl_FragColor = vec4(pow(sum / all, vec3(1.0 / 2.2)), 1.0);
}
)";
constexpr double kSizeForHeight = 0.004;

}

namespace blur {

bool Draw(GLuint picture, int width, int height, double nearest, double farthest, const looks::Look &look) {
    static const GLuint program = quad::MakeProgram(kBlur);
    static quad::Target color, depth;
    if (!program) return false;
    framebuffer::KeepState keep;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDepthMask(true);
    glActiveTexture(GL_TEXTURE1);
    depth.Take(picture, width, height, false);
    glBindTexture(GL_TEXTURE_2D, depth.texture);
    glActiveTexture(GL_TEXTURE0);
    color.Take(picture, width, height, true);
    glBindTexture(GL_TEXTURE_2D, color.texture);
    {
        const quad::Drawing drawing(program, picture, width, height);
        glUniform1i(drawing.Place("picture"), 0);
        glUniform1i(drawing.Place("depth"), 1);
        glUniform2f(drawing.Place("pixel"), 1.0f / float(width), 1.0f / float(height));
        glUniform2f(drawing.Place("range"), float(nearest), float(farthest));
        glUniform4f(drawing.Place("limits"), float(look.blurredUntil), float(look.sharpFrom), float(look.sharpTo), float(look.blurredFrom));
        glUniform1f(drawing.Place("most"), float(look.blurSize * height * kSizeForHeight));
    }
    glPopAttrib();
    return true;
}

}
