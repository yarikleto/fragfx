#include "effectdrawing.h"
#include "../platform/second_opengl.h"
#include "framebuffer.h"
#include "quad.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <utility>

namespace {

using Clock = std::chrono::steady_clock;
using platform::SharedPicture;

constexpr auto kLookAgainAfter = std::chrono::seconds(1);
constexpr const char *kDistance = R"(#version 120
varying vec2 at;
uniform sampler2D depth;
void main() {
    float z = texture2D(depth, at).x;
    gl_FragColor = vec4(z < 0.1 ? z * 10.0 : z);
}
)";

struct Shared {
    SharedPicture picture;
    GLuint texture = 0, framebuffer = 0;

    Shared(int width, int height, SharedPicture::Kind kind) : picture(width, height, kind) { Attach(texture, framebuffer); }
    ~Shared() {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &texture);
    }
    Shared(const Shared &) = delete;

    void Attach(GLuint &into, GLuint &through) const {
        glGenTextures(1, &into);
        glGenFramebuffers(1, &through);
        glBindFramebuffer(GL_FRAMEBUFFER, through);
        if (picture.IsReady() && picture.Bind(into)) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_RECTANGLE_ARB, into, 0);
    }
};

struct Exchange {
    int width, height;
    Shared color, depth, out;
    bool isReady = false;
    Exchange(int w, int h) : width(w), height(h), color(w, h, SharedPicture::Color), depth(w, h, SharedPicture::Number), out(w, h, SharedPicture::Color) {}
};

struct Chain {
    effectdrawing::Use use;
    std::unique_ptr<effects::Canvas> canvas;
    effects::Size size;
    effects::Loaded loaded;
    Clock::time_point when;
    bool isStale = true;
};

struct Inside {
    GLuint textures[3] = {}, framebuffers[3] = {};
};

template <typename Value> Value &KeptUntilExit() { return *new Value; }

std::unique_ptr<Exchange> &g_exchange = KeptUntilExit<std::unique_ptr<Exchange>>();
Inside g_inside;
std::vector<std::unique_ptr<Chain>> &g_chains = KeptUntilExit<std::vector<std::unique_ptr<Chain>>>();
std::vector<std::string> g_folders;
effects::Moment (*g_clock)() = nullptr;
effects::Moment g_now;

void DropInside() {
    glDeleteFramebuffers(3, g_inside.framebuffers);
    glDeleteTextures(3, g_inside.textures);
    g_inside = {};
}

bool Prepare(int width, int height) {
    if (g_exchange && g_exchange->width == width && g_exchange->height == height) return g_exchange->isReady;
    g_exchange = std::make_unique<Exchange>(width, height);
    Exchange &e = *g_exchange;
    const platform::SecondOpenGl opengl;
    DropInside();
    size_t i = 0;
    for (const Shared *shared : {&e.color, &e.depth, &e.out}) {
        if (!shared->picture.IsReady()) return false;
        shared->Attach(g_inside.textures[i], g_inside.framebuffers[i]);
        i++;
    }
    return e.isReady = true;
}

void Give(GLuint picture, int width, int height) {
    static const GLuint program = quad::MakeProgram(kDistance);
    static quad::Target depth;
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, picture);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, g_exchange->color.framebuffer);
    glBlitFramebufferEXT(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glActiveTexture(GL_TEXTURE0);
    glDepthMask(true);
    depth.Take(picture, width, height, false);
    glBindTexture(GL_TEXTURE_2D, depth.texture);
    {
        const quad::Drawing drawing(program, g_exchange->depth.framebuffer, width, height);
        glUniform1i(drawing.Place("depth"), 0);
    }
    glFlushRenderAPPLE();
}

void Refresh(Chain &chain, effects::Size size) {
    const bool isOtherSize = !chain.canvas || chain.size.width != size.width || chain.size.height != size.height;
    const bool looksAgain = !g_now.isRecorded && Clock::now() - chain.when > kLookAgainAfter;
    if (!isOtherSize && !chain.isStale && !looksAgain) return;
    std::string ignored;
    effects::Loaded loaded;
    if (effects::Load(chain.use.choice, g_folders, size, loaded, ignored)) chain.loaded = std::move(loaded);
    if (isOtherSize) chain.canvas = std::make_unique<effects::Canvas>(size), chain.size = size;
    chain.canvas->Use(chain.loaded);
    chain.when = Clock::now();
    chain.isStale = false;
}

template <typename Fits> std::unique_ptr<Chain> TakeChain(std::vector<std::unique_ptr<Chain>> &from, Fits fits) {
    const auto found = std::find_if(from.begin(), from.end(), [&](const auto &chain) { return chain && fits(chain->use); });
    return found == from.end() ? nullptr : std::move(*found);
}

}

namespace effectdrawing {

bool IsAvailable() { return platform::SecondOpenGl::IsThere(); }
void UseClock(effects::Moment (*now)()) { g_clock = now; }

void UseFolders(const std::vector<std::string> &folders) {
    g_folders = folders;
    for (const auto &chain : g_chains) chain->isStale = true;
}
const std::vector<std::string> &Folders() { return g_folders; }

void NextPicture(const std::vector<Use> &uses) {
    if (g_clock) g_now = g_clock();
    std::vector<std::unique_ptr<Chain>> before = std::exchange(g_chains, {});
    g_chains.resize(uses.size());
    for (size_t i = 0; i < uses.size(); i++)
        g_chains[i] = TakeChain(before, [&](const Use &use) { return use.pass == uses[i].pass && use.choice == uses[i].choice && looks::Same(use.look, uses[i].look); });
    for (size_t i = 0; i < uses.size(); i++) {
        if (g_chains[i]) continue;
        g_chains[i] = TakeChain(before, [&](const Use &use) { return use.pass == uses[i].pass && use.choice.preset == uses[i].choice.preset; });
        if (!g_chains[i]) g_chains[i] = std::make_unique<Chain>();
        g_chains[i]->use = uses[i];
        g_chains[i]->isStale = true;
    }
    if (before.empty()) return;
    const platform::SecondOpenGl opengl;
    before.clear();
}

GLuint Draw(size_t use, GLuint picture, int width, int height) {
    if (use >= g_chains.size() || !IsAvailable()) return picture;
    const framebuffer::KeepState keep;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    const bool isReady = Prepare(width, height);
    if (isReady) {
        Give(picture, width, height);
        const platform::SecondOpenGl opengl;
        Refresh(*g_chains[use], {width, height});
        g_chains[use]->canvas->Draw(g_inside.framebuffers[0], g_inside.framebuffers[1], g_inside.framebuffers[2], g_now);
        glFlush();
    }
    if (isReady) {
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, g_exchange->out.texture);
        g_exchange->out.picture.Bind(g_exchange->out.texture);
    }
    glPopAttrib();
    return isReady ? g_exchange->out.framebuffer : picture;
}

effects::Size LastSize() { return g_exchange ? effects::Size{g_exchange->width, g_exchange->height} : effects::Size{}; }

std::string ProblemOf(const presets::Choice &choice, const std::string &effect) {
    for (const auto &chain : g_chains) {
        if (!chain || !chain->canvas || chain->use.choice.preset != choice.preset) continue;
        const auto problem = chain->canvas->Problems().find(effect);
        if (problem != chain->canvas->Problems().end()) return problem->second;
    }
    return "";
}

std::vector<std::string> Problems(const presets::Choice &choice, const effects::Loaded &loaded) {
    std::vector<std::string> all = effects::Problems(loaded);
    for (const effects::Effect &effect : loaded.effects)
        if (const std::string problem = effect.Works() ? ProblemOf(choice, effect.Id()) : ""; !problem.empty()) all.push_back("the effect " + effect.name + " is left out: " + problem);
    return all;
}

void Rest() {
    if (g_chains.empty()) return;
    const platform::SecondOpenGl opengl;
    g_chains.clear();
}

}
