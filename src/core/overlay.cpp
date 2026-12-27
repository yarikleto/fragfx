#include "overlay.h"
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <algorithm>
#include <atomic>
#include <deque>
#include <dlfcn.h>
#include <mutex>
#include <thread>

namespace {

using Lines = std::vector<pathdraw::Line>;

std::mutex g_mutex;
std::deque<Lines> g_waiting;
Lines g_shown;
std::thread::id g_pushedBy;
int g_framesAlone = 0; // frames since the last view
std::atomic<bool> g_any{false};
std::atomic<double> g_aspect{4.0 / 3};

constexpr int kMostFramesAlone = 5;
constexpr GLenum kMustBeOff[] = {GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_ALPHA_TEST, GL_FOG,
                                 GL_LIGHTING, GL_FRAMEBUFFER_SRGB_EXT, GL_VERTEX_PROGRAM_ARB, GL_FRAGMENT_PROGRAM_ARB};

// With a thread of its own the game shows each frame one view later. So one view always waits then.
bool Next(Lines &lines) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const size_t behind = g_pushedBy == std::this_thread::get_id() ? 0 : 1;
    while (g_waiting.size() > behind + 1) g_waiting.pop_front();
    if (g_waiting.size() > behind) {
        g_shown = std::move(g_waiting.front());
        g_waiting.pop_front();
    }
    if (++g_framesAlone > kMostFramesAlone) g_shown.clear();
    lines = g_shown;
    return !lines.empty();
}

int Get(GLenum name) {
    GLint value = 0;
    glGetIntegerv(name, &value);
    return value;
}

void Draw(const Lines &lines, int width, int height) {
    const int drawBuffer = Get(GL_DRAW_FRAMEBUFFER_BINDING_EXT), readBuffer = Get(GL_READ_FRAMEBUFFER_BINDING_EXT);
    const int program = Get(GL_CURRENT_PROGRAM), array = Get(GL_ARRAY_BUFFER_BINDING), elements = Get(GL_ELEMENT_ARRAY_BUFFER_BINDING);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    glDrawBuffer(GL_BACK);
    glUseProgram(0);
    for (GLenum name : kMustBeOff) glDisable(name);
    for (int plane = 0; plane < 6; plane++) glDisable(GLenum(GL_CLIP_PLANE0 + plane));
    for (int unit = 0, units = Get(GL_MAX_TEXTURE_UNITS); unit < units; unit++) {
        glActiveTexture(GLenum(GL_TEXTURE0 + unit));
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_TEXTURE_3D);
        glDisable(GL_TEXTURE_CUBE_MAP);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glColorMask(true, true, true, false);
    glViewport(0, 0, width, height);
    for (GLenum matrix : {GL_PROJECTION, GL_MODELVIEW}) glMatrixMode(matrix), glPushMatrix(), glLoadIdentity();
    const float thin = std::max(1.5f, float(height) / 540);
    for (const bool shadow : {true, false}) { // a dark edge keeps the lines visible in front of a bright sky
        glLineWidth(shadow ? thin + 2 : thin);
        glBegin(GL_LINES);
        for (const auto &line : lines) {
            if (shadow) glColor4f(0, 0, 0, 0.45f);
            else glColor4f(line.color.red, line.color.green, line.color.blue, 1);
            glVertex2dv(line.from);
            glVertex2dv(line.to);
        }
        glEnd();
    }
    for (GLenum matrix : {GL_PROJECTION, GL_MODELVIEW}) glMatrixMode(matrix), glPopMatrix();
    glPopClientAttrib();
    glPopAttrib();
    glUseProgram(GLuint(program));
    glBindBuffer(GL_ARRAY_BUFFER, GLuint(array));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, GLuint(elements));
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, GLuint(drawBuffer));
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, GLuint(readBuffer));
}

} // namespace

namespace overlay {

double Aspect() { return g_aspect; }

void Push(Lines lines) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pushedBy = std::this_thread::get_id();
    g_waiting.push_back(std::move(lines));
    if (g_waiting.size() > 8) g_waiting.pop_front();
    g_framesAlone = 0;
    g_any = true;
}

void Clear() {
    if (!g_any.exchange(false)) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_waiting.clear();
    g_shown.clear();
}

void OnFrame(void *sdlWindow) {
    if (!g_any) return;
    static const auto drawableSize = reinterpret_cast<void (*)(void *, int *, int *)>(dlsym(RTLD_DEFAULT, "SDL_GL_GetDrawableSize"));
    int width = 0, height = 0;
    if (drawableSize) drawableSize(sdlWindow, &width, &height);
    if (width <= 0 || height <= 0) return;
    g_aspect = double(width) / height;
    Lines lines;
    if (Next(lines)) Draw(lines, width, height);
}

} // namespace overlay
