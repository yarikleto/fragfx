#include "../src/core/sum.h"
#include <OpenGL/OpenGL.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}

constexpr int kWidth = 256, kHeight = 64, kPictures = 3;
using Bytes = std::vector<uint8_t>;

static double Light(double stored) { return stored <= 0.04045 ? stored / 12.92 : std::pow((stored + 0.055) / 1.055, 2.4); }
static double Stored(double light) { return light <= 0.0031308 ? light * 12.92 : 1.055 * std::pow(light, 1 / 2.4) - 0.055; }

static Bytes Random() {
    Bytes bytes(size_t(kWidth) * kHeight * 4);
    for (uint8_t &byte : bytes) byte = uint8_t(rand() >> 5);
    return bytes;
}

static GLuint g_framebuffer = 0, g_textures[2];
static void Show(const Bytes &bytes) {
    if (!g_framebuffer) glGenFramebuffersEXT(1, &g_framebuffer), glGenTextures(2, g_textures);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_framebuffer);
    glBindTexture(GL_TEXTURE_2D, g_textures[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8_EXT, kWidth, kHeight, 0, GL_DEPTH_STENCIL_EXT, GL_UNSIGNED_INT_24_8_EXT, nullptr);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, g_textures[1], 0);
    glBindTexture(GL_TEXTURE_2D, g_textures[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kWidth, kHeight, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, bytes.data());
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, g_textures[0], 0);
}

static int WorstDifference(const Bytes &made, const std::vector<double> &wanted) {
    double worst = made.size() == wanted.size() ? 0 : 999;
    for (size_t y = 0; y < size_t(kHeight) && worst < 999; y++)
        for (size_t x = 0; x < size_t(kWidth) * 4; x++)
            worst = std::max(worst, std::fabs(made[y * kWidth * 4 + x] - wanted[(size_t(kHeight) - 1 - y) * kWidth * 4 + x]));
    return int(std::ceil(worst - 0.51));
}

static bool AddsUp(sum::Values values, int samples, double trail) {
    const bool isLight = values == sum::Values::Light;
    sum::Copy copy(values);
    std::vector<double> sums(size_t(kWidth) * kHeight * 4, 0);
    shutter::Part part = shutter::FirstPart({samples, 180, trail});
    for (int picture = 0; picture < kPictures; picture++) {
        const double before = picture ? trail / 100 : 0;
        for (double &one : sums) one *= before;
        for (int sample = 0; sample < samples; sample++, part = part.Next()) {
            const Bytes bytes = Random();
            for (size_t i = 0; i < bytes.size(); i++) sums[i] += (isLight && i % 4 != 3 ? Light(bytes[i] / 255.0) : bytes[i] / 255.0) * (1 - before) / samples;
            Show(bytes);
            copy.Take(g_framebuffer, kWidth, kHeight, part);
        }
        std::vector<double> wanted = sums;
        for (size_t i = 0; i < wanted.size(); i++) wanted[i] = 255 * (isLight && i % 4 != 3 ? Stored(wanted[i]) : wanted[i]);
        Bytes made;
        if (!copy.Read(made) || WorstDifference(made, wanted) > 0) return false;
    }
    return true;
}

int main() {
    const CGLPixelFormatAttribute wanted[] = {kCGLPFAAccelerated, CGLPixelFormatAttribute(0)};
    CGLPixelFormatObj format = nullptr;
    CGLContextObj context = nullptr;
    GLint formats = 0;
    if (CGLChoosePixelFormat(wanted, &format, &formats) || !format || CGLCreateContext(format, nullptr, &context) || CGLSetCurrentContext(context)) {
        printf("FAIL no OpenGL\n");
        return 1;
    }
    for (const int samples : {2, 8, 64}) {
        Expect("adds light like the processor", AddsUp(sum::Values::Light, samples, 0));
        Expect("adds stored values like the processor", AddsUp(sum::Values::Stored, samples, 0));
    }
    Expect("keeps a trail", AddsUp(sum::Values::Light, 4, 50) && AddsUp(sum::Values::Stored, 4, 90));

    const Bytes still = Random();
    for (const sum::Values values : {sum::Values::Light, sum::Values::Stored})
        for (const double trail : {0.0, 60.0}) {
            sum::Copy copy(values);
            shutter::Part part = shutter::FirstPart({64, 180, trail});
            Bytes made;
            for (int i = 0; i < 128; i++, part = part.Next()) Show(still), copy.Take(g_framebuffer, kWidth, kHeight, part);
            Expect("a picture that does not move stays the same", copy.Read(made) && WorstDifference(made, {still.begin(), still.end()}) == 0 && [&] {
                for (size_t i = 0; i < still.size(); i++)
                    if (made[i] != still[(size_t(kHeight) - 1 - i / (kWidth * 4)) * kWidth * 4 + i % (kWidth * 4)]) return false;
                return true;
            }());
        }

    sum::Copy withDepth;
    Show(still);
    glEnable(GL_FRAMEBUFFER_SRGB_EXT);
    glColorMask(true, false, true, false);
    glClearDepth(0.25);
    glClear(GL_DEPTH_BUFFER_BIT);
    withDepth.KeepDepth(g_framebuffer, kWidth, kHeight);
    withDepth.Take(g_framebuffer, kWidth, kHeight, shutter::FirstPart({2, 180, 0}));
    withDepth.Take(g_framebuffer, kWidth, kHeight, shutter::FirstPart({2, 180, 0}).Next());
    GLint now = 0;
    GLboolean mask[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &now);
    glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    Expect("the state of the game stays", GLuint(now) == g_framebuffer && glIsEnabled(GL_FRAMEBUFFER_SRGB_EXT) && mask[0] && !mask[1] && mask[2] && !mask[3]);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, withDepth.Picture());
    float depth = 0;
    glReadPixels(5, 5, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
    Expect("the picture has the kept distance", std::fabs(depth - 0.25) < 1e-4 && glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT);
    Expect("no error is left", glGetError() == GL_NO_ERROR);
    return g_failed != 0;
}
