// Blurs a made-up picture without the game: stripes, near on the left and far on the right.
#include "../src/core/blur.h"
#include <OpenGL/OpenGL.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}

constexpr int kWidth = 128, kHeight = 64;
constexpr double kNearest = 7, kFarthest = 9000;

static float DepthOf(double distance) { return float((kFarthest - kNearest * kFarthest / distance) / (kFarthest - kNearest)); }

static GLuint MakePicture() {
    GLuint picture = 0, textures[2];
    glGenFramebuffersEXT(1, &picture);
    glGenTextures(2, textures);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, picture);
    glBindTexture(GL_TEXTURE_2D, textures[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kWidth, kHeight, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, textures[0], 0);
    glBindTexture(GL_TEXTURE_2D, textures[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8_EXT, kWidth, kHeight, 0, GL_DEPTH_STENCIL_EXT, GL_UNSIGNED_INT_24_8_EXT, nullptr);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, textures[1], 0);
    return picture;
}

static void DrawStripes() {
    glEnable(GL_SCISSOR_TEST);
    for (int x = 0; x < kWidth; x += 2) {
        const float light = x / 2 % 2 ? 1 : 0;
        glScissor(x, 0, 2, kHeight);
        glClearColor(light, light, light, 1);
        glClearDepth(DepthOf(x < kWidth / 2 ? 100 : 3000));
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    glDisable(GL_SCISSOR_TEST);
}

// How much the stripes between two columns differ, from 0 to 255.
static int Contrast(int from, int to) {
    std::vector<uint8_t> row(kWidth);
    glReadPixels(0, kHeight / 2, kWidth, 1, GL_RED, GL_UNSIGNED_BYTE, row.data());
    int least = 255, most = 0;
    for (int x = from; x < to; x++) least = std::min<int>(least, row[size_t(x)]), most = std::max<int>(most, row[size_t(x)]);
    return most - least;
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
    const GLuint picture = MakePicture();
    looks::Look look;
    look.blur = true;
    for (const char *turn : {"far is blurred", "far is blurred again"}) {
        DrawStripes();
        const bool drawn = blur::Draw(picture, kWidth, kHeight, kNearest, kFarthest, look);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, picture);
        Expect(turn, drawn && Contrast(80, 120) < 200);
        Expect("near stays sharp", Contrast(8, 48) == 255);
    }
    look.blurredUntil = 200, look.sharpFrom = 400, look.sharpTo = 5000, look.blurredFrom = 6000;
    DrawStripes();
    blur::Draw(picture, kWidth, kHeight, kNearest, kFarthest, look);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, picture);
    Expect("near is blurred", Contrast(8, 48) < 200);
    Expect("far stays sharp", Contrast(80, 120) == 255);
    bool complete = true;
    for (GLuint i = 1; i < 100; i++) {
        if (!glIsFramebufferEXT(i)) continue;
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, i);
        complete = complete && glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
    }
    Expect("all framebuffers are complete", complete);
    Expect("no error is left", glGetError() == GL_NO_ERROR);
    return g_failed != 0;
}
