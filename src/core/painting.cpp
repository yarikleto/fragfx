#include "painting.h"
#include "../platform/drawing.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

using DrawElementsFn = void (*)(GLenum, GLuint, GLuint, GLsizei, GLenum, const void *);
using DrawElementsFromFn = void (*)(GLenum, GLuint, GLuint, GLsizei, GLenum, const void *, GLint);
using DrawArraysFn = void (*)(GLenum, GLint, GLsizei);
using NumbersFn = void (*)(GLint, GLsizei, const GLfloat *);
using WholeFn = void (*)(GLint, GLint);
using NumberFn = void (*)(GLint, GLfloat);
using ProgramFn = void (*)(GLhandleARB);
DrawElementsFn g_drawElements = nullptr;
DrawElementsFromFn g_drawElementsFrom = nullptr;
DrawArraysFn g_drawArrays = nullptr;
NumbersFn g_numbers = nullptr;
WholeFn g_whole = nullptr, g_wholeArb = nullptr;
NumberFn g_number = nullptr;
ProgramFn g_link = nullptr, g_delete = nullptr;

// The colors come from values that OpenGL has anyway, so the second program has the same variables as the first.
constexpr int kSettingsUnit = 5, kTintUnit = 6, kColorUnit = 7;
// How the game puts what it draws over the picture. Each needs another way to keep soft edges.
enum Mix { kStraight, kDarkened, kAdded, kMultiplied };
constexpr const char *kLastLines = R"(
    vec4 afxIs = gl_FragData[0], afxColor = gl_TextureEnvColor[7], afxTint = gl_TextureEnvColor[6], afxHow = gl_TextureEnvColor[5];
    vec3 afxTinted = afxIs.xyz * afxTint.xyz;
    if (afxHow.x < 0.5) gl_FragData[0] = vec4(mix(afxTinted, afxColor.xyz, afxColor.w), afxIs.w * afxTint.w);
    else if (afxHow.x < 1.5) gl_FragData[0] = vec4(mix(afxTinted, afxColor.xyz * afxIs.w, afxColor.w), afxIs.w) * afxTint.w;
    else if (afxHow.x < 2.5) gl_FragData[0] = vec4(mix(afxTinted, afxColor.xyz * min(1.0, max(afxIs.x, max(afxIs.y, afxIs.z))), afxColor.w), afxIs.w) * afxTint.w;
    else {
        vec3 afxChange = abs(afxIs.xyz - afxHow.yyy) / afxHow.yyy;
        if (afxColor.w > 0.5) gl_FragData[0] = vec4(afxColor.xyz, min(1.0, max(afxChange.x, max(afxChange.y, afxChange.z))) * afxTint.w);
        else gl_FragData[0] = vec4(mix(afxHow.yyy, afxTinted, afxTint.w), afxIs.w);
    }
}
)";

struct Variable {
    GLint from, to; // its places in both programs
    GLenum type;
    GLint size;
    std::vector<GLfloat> numbers;
    std::vector<GLint> whole;
};
struct Second {
    GLuint program = 0; // 0: this shader stays as it is
    std::vector<Variable> variables;
    bool isRead = false, changed = true;
};
std::unordered_map<GLuint, Second> g_seconds;
bool g_following = false;

thread_local const painting::Paint *t_paint = nullptr;
thread_local const painting::Question *t_question = nullptr;

GLint Get(GLenum name) {
    GLint value = 0;
    glGetIntegerv(name, &value);
    return value;
}

GLuint WithLastLines(GLuint shader) {
    GLint length = 0, worked = 0;
    glGetShaderiv(shader, GL_SHADER_SOURCE_LENGTH, &length);
    std::string text(size_t(std::max(length, 1)), 0);
    glGetShaderSource(shader, length, nullptr, text.data());
    text.resize(strlen(text.c_str()));
    const size_t end = text.rfind('}');
    if (end == std::string::npos || text.find("gl_FragData[0]") == std::string::npos) return 0;
    text = text.substr(0, end) + kLastLines;
    const char *all = text.c_str();
    const GLuint changed = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(changed, 1, &all, nullptr);
    glCompileShader(changed);
    glGetShaderiv(changed, GL_COMPILE_STATUS, &worked);
    if (worked) return changed;
    glDeleteShader(changed);
    return 0;
}

GLuint MakeSecond(GLuint first) {
    GLuint shaders[8];
    GLsizei count = 0;
    glGetAttachedShaders(first, 8, &count, shaders);
    const GLuint second = glCreateProgram();
    bool changed = false;
    for (GLsizei i = 0; i < count; i++) {
        GLint type = 0;
        glGetShaderiv(shaders[i], GL_SHADER_TYPE, &type);
        const GLuint own = type == GL_FRAGMENT_SHADER ? WithLastLines(shaders[i]) : 0;
        glAttachShader(second, own ? own : shaders[i]);
        if (own) glDeleteShader(own), changed = true;
    }
    GLint inputs = 0, worked = 0;
    glGetProgramiv(first, GL_ACTIVE_ATTRIBUTES, &inputs);
    for (GLint i = 0; i < inputs; i++) {
        char name[256];
        GLint size;
        GLenum type;
        glGetActiveAttrib(first, GLuint(i), sizeof name, nullptr, &size, &type, name);
        const GLint place = glGetAttribLocation(first, name);
        if (place >= 0) glBindAttribLocation(second, GLuint(place), name);
    }
    if (changed) glLinkProgram(second), glGetProgramiv(second, GL_LINK_STATUS, &worked);
    if (worked) return second;
    glDeleteProgram(second);
    return 0;
}

std::vector<Variable> VariablesOf(GLuint first, GLuint second) {
    std::vector<Variable> variables;
    GLint count = 0;
    glGetProgramiv(first, GL_ACTIVE_UNIFORMS, &count);
    for (GLint i = 0; i < count; i++) {
        char name[256];
        Variable v{};
        glGetActiveUniform(first, GLuint(i), sizeof name, nullptr, &v.size, &v.type, name);
        if (!strncmp(name, "gl_", 3)) continue;
        if (char *bracket = strchr(name, '[')) *bracket = 0;
        v.from = glGetUniformLocation(first, name), v.to = glGetUniformLocation(second, name);
        if (v.type == GL_FLOAT_VEC4) v.numbers.resize(size_t(v.size) * 4);
        else if (v.type == GL_FLOAT) v.numbers.resize(size_t(v.size));
        else v.whole.resize(size_t(v.size));
        if (v.from >= 0 && v.to >= 0) variables.push_back(std::move(v));
    }
    return variables;
}

void ReadVariables(GLuint first, Second &second) {
    for (Variable &v : second.variables)
        for (GLint i = 0; i < v.size; i++) {
            if (v.type == GL_FLOAT_VEC4) glGetUniformfv(first, v.from + i, &v.numbers[size_t(i) * 4]);
            else if (v.type == GL_FLOAT) glGetUniformfv(first, v.from + i, &v.numbers[size_t(i)]);
            else glGetUniformiv(first, v.from + i, &v.whole[size_t(i)]);
        }
    second.isRead = second.changed = true;
}

void WriteVariables(Second &second) {
    for (const Variable &v : second.variables) {
        if (v.type == GL_FLOAT_VEC4) glUniform4fv(v.to, v.size, v.numbers.data());
        else if (v.type == GL_FLOAT) glUniform1fv(v.to, v.size, v.numbers.data());
        else glUniform1iv(v.to, v.size, v.whole.data());
    }
    second.changed = false;
}

template <typename T> void Follow(GLint place, GLsizei count, const T *values, size_t each) {
    if (!g_following) return;
    const auto known = g_seconds.find(GLuint(Get(GL_CURRENT_PROGRAM)));
    if (known == g_seconds.end() || !known->second.isRead) return;
    for (Variable &v : known->second.variables) {
        if (place < v.from || place >= v.from + v.size) continue;
        const size_t first = size_t(place - v.from) * each, all = size_t(count) * each;
        auto copy = [&](auto &into) {
            for (size_t i = 0; i < all && first + i < into.size(); i++) into[first + i] = std::decay_t<decltype(into[0])>(values[i]);
        };
        v.whole.empty() ? copy(v.numbers) : copy(v.whole);
        known->second.changed = true;
        return;
    }
}

void OnNumbers(GLint place, GLsizei count, const GLfloat *values) { g_numbers(place, count, values), Follow(place, count, values, 4); }
void OnWhole(GLint place, GLint value) { g_whole(place, value), Follow(place, 1, &value, 1); }
void OnWholeArb(GLint place, GLint value) { g_wholeArb(place, value), Follow(place, 1, &value, 1); }
void OnNumber(GLint place, GLfloat value) { g_number(place, value), Follow(place, 1, &value, 1); }

void Forget(GLhandleARB program) {
    const auto known = g_seconds.find(GLuint(uintptr_t(program)));
    if (known == g_seconds.end()) return;
    if (known->second.program) glDeleteProgram(known->second.program);
    g_seconds.erase(known);
}
void OnLink(GLhandleARB program) { Forget(program), g_link(program); }
void OnDelete(GLhandleARB program) { Forget(program), g_delete(program); }

float ToLight(float shade) { return shade <= 0.04045f ? shade / 12.92f : powf((shade + 0.055f) / 1.055f, 2.4f); }

void SetColors(const painting::Paint &paint, const GLfloat (&settings)[4]) {
    painting::Paint now = paint;
    if (glIsEnabled(GL_FRAMEBUFFER_SRGB_EXT))
        for (int i = 0; i < 3; i++) now.color[i] = ToLight(now.color[i]), now.tint[i] = ToLight(now.tint[i]);
    const GLint unit = Get(GL_ACTIVE_TEXTURE);
    for (const auto &[at, values] : {std::pair<int, const GLfloat *>{kSettingsUnit, settings}, {kTintUnit, now.tint}, {kColorUnit, now.color}}) {
        glActiveTexture(GLenum(GL_TEXTURE0 + at));
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, values);
    }
    glActiveTexture(GLenum(unit));
}

struct Blending {
    GLint from = Get(GL_BLEND_SRC_RGB), to = Get(GL_BLEND_DST_RGB), fromAlpha = Get(GL_BLEND_SRC_ALPHA), toAlpha = Get(GL_BLEND_DST_ALPHA);
    bool on = glIsEnabled(GL_BLEND), changed = false;

    GLfloat Neutral() const { return from == GL_DST_COLOR && to == GL_SRC_COLOR ? 0.5f : 1; }
    Mix Kind() const {
        if (!on || from == GL_SRC_ALPHA) return kStraight;
        if (from == GL_DST_COLOR || (from == GL_ZERO && to == GL_SRC_COLOR)) return kMultiplied;
        if (from == GL_ONE) return to == GL_ONE_MINUS_SRC_ALPHA ? kDarkened : to == GL_ZERO ? kStraight : kAdded;
        return kStraight;
    }
    void Change(GLenum source, GLenum destination) {
        changed = true;
        glEnable(GL_BLEND);
        glBlendFuncSeparate(source, destination, GL_ONE, GL_ZERO);
    }
    ~Blending() {
        if (!changed) return;
        if (!on) glDisable(GL_BLEND);
        glBlendFuncSeparate(GLenum(from), GLenum(to), GLenum(fromAlpha), GLenum(toAlpha));
    }
};

template <typename F> void Colored(F draw) {
    const GLuint first = GLuint(Get(GL_CURRENT_PROGRAM));
    const auto [known, isNew] = g_seconds.try_emplace(first);
    Second &second = known->second;
    if (isNew && first && (second.program = MakeSecond(first))) second.variables = VariablesOf(first, second.program);
    if (!second.program) return draw();
    if (!second.isRead) ReadVariables(first, second);

    painting::Paint paint = *t_paint;
    Blending blending;
    GLfloat oldColor[4];
    glGetFloatv(GL_BLEND_COLOR, oldColor);
    const Mix mix = blending.Kind();
    if (!blending.on && paint.tint[3] < 1) { // what is solid says nothing useful about transparency
        glBlendColor(0, 0, 0, paint.tint[3]);
        blending.Change(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        paint.tint[3] = 1;
    } else if (mix == kMultiplied && paint.color[3] > 0) blending.Change(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(second.program);
    SetColors(paint, {GLfloat(mix), blending.Neutral(), 0, 0});
    if (second.changed) WriteVariables(second);
    draw();
    glUseProgram(first);
    if (blending.changed) glBlendColor(oldColor[0], oldColor[1], oldColor[2], oldColor[3]);
}

// Of the picture that is drawn into, also if it is a smoothed one.
float DepthAt(int x, int y, GLuint picture) {
    static GLuint framebuffer = 0, depth = 0;
    static GLint width = 0, height = 0;
    GLint view[4];
    glGetIntegerv(GL_VIEWPORT, view);
    const GLint read = Get(GL_READ_FRAMEBUFFER_BINDING_EXT), buffer = Get(GL_PIXEL_PACK_BUFFER_BINDING), old = Get(GL_RENDERBUFFER_BINDING_EXT);
    if (!framebuffer) glGenFramebuffersEXT(1, &framebuffer), glGenRenderbuffersEXT(1, &depth);
    const GLint needsWidth = std::max(view[0] + view[2], x + 1), needsHeight = std::max(view[1] + view[3], y + 1);
    if (width != needsWidth || height != needsHeight) {
        width = needsWidth, height = needsHeight;
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, depth);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH24_STENCIL8_EXT, width, height);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, depth);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, GLuint(old));
    }
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, picture);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, framebuffer);
    glBlitFramebufferEXT(0, 0, width, height, 0, 0, width, height, GL_DEPTH_BUFFER_BIT, GL_NEAREST); // only the pixel that is open
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, framebuffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    float value = 1;
    glReadPixels(x, y, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &value);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(buffer));
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, GLuint(read));
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, picture);
    return value;
}

template <typename F> void Asked(const painting::Question &question, F draw) {
    GLint busy = 0;
    glGetQueryiv(GL_SAMPLES_PASSED, GL_CURRENT_QUERY, &busy);
    if (busy || GLuint(Get(GL_DRAW_FRAMEBUFFER_BINDING_EXT)) != question.picture) return draw();
    static GLuint query = 0;
    if (!query) glGenQueries(1, &query);
    glPushAttrib(GL_SCISSOR_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(question.x, question.y, 1, 1);
    glBeginQuery(GL_SAMPLES_PASSED, query);
    draw();
    glEndQuery(GL_SAMPLES_PASSED);
    GLuint samples = 0;
    glGetQueryObjectuiv(query, GL_QUERY_RESULT, &samples);
    if (samples) question.touched(DepthAt(question.x, question.y, question.picture));
    glPopAttrib();
}

template <typename F> void Draw(F draw) {
    if (t_question) Asked(*t_question, draw);
    else if (t_paint) Colored(draw);
    else draw();
}
void OnDrawElements(GLenum mode, GLuint first, GLuint last, GLsizei count, GLenum type, const void *at) {
    Draw([&] { g_drawElements(mode, first, last, count, type, at); });
}
void OnDrawElementsFrom(GLenum mode, GLuint first, GLuint last, GLsizei count, GLenum type, const void *at, GLint base) {
    Draw([&] { g_drawElementsFrom(mode, first, last, count, type, at, base); });
}
void OnDrawArrays(GLenum mode, GLint first, GLsizei count) {
    Draw([&] { g_drawArrays(mode, first, count); });
}

template <typename F> bool Replace(const char *name, F replacement, F &original) {
    return platform::ReplaceOpenGl(name, reinterpret_cast<void *>(replacement), reinterpret_cast<void **>(&original));
}

} // namespace

namespace painting {

bool Hook() {
    static const bool hooked = Replace("glUniform4fv", OnNumbers, g_numbers) && Replace("glUniform1i", OnWhole, g_whole) &&
                               Replace("glUniform1iARB", OnWholeArb, g_wholeArb) && Replace("glUniform1f", OnNumber, g_number) &&
                               Replace("glLinkProgramARB", OnLink, g_link) && Replace("glDeleteObjectARB", OnDelete, g_delete) &&
                               Replace("glDrawRangeElements", OnDrawElements, g_drawElements) &&
                               Replace("glDrawRangeElementsBaseVertex", OnDrawElementsFrom, g_drawElementsFrom) &&
                               Replace("glDrawArrays", OnDrawArrays, g_drawArrays);
    return hooked;
}

void Use(const Paint *paint) {
    if (paint) g_following = true;
    t_paint = paint;
}

void Ask(const Question *question) { t_question = question; }

void Rest() {
    if (!g_following) return;
    g_following = false;
    for (auto &[first, second] : g_seconds) second.isRead = false;
}

} // namespace painting
