#include "effectcanvas.h"
#include "../platform/picture_file.h"
#include "effectprogram.h"
#include "opengl4.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <set>
#include <tuple>

namespace effects {
namespace {

namespace fx = reshadefx::effect;

constexpr int kWarmUp = 60;
constexpr GLenum kSrgbDecode = 0x8A48, kDecode = 0x8A49, kSkipDecode = 0x8A4A;

struct Format {
    GLenum internal, data = GL_RGBA, type = GL_FLOAT;
    bool IsWhole() const { return data == GL_RGBA_INTEGER; }
};
Format FormatOf(fx::texture_format format, bool srgb) {
    using F = fx::texture_format;
    switch (format) {
    case F::r8: return {GL_R8};
    case F::r16f: return {GL_R16F};
    case F::r16: return {GL_R16};
    case F::r32f: return {GL_R32F};
    case F::r32u: return {GL_R32UI, GL_RGBA_INTEGER, GL_UNSIGNED_INT};
    case F::r32i: return {GL_R32I, GL_RGBA_INTEGER, GL_INT};
    case F::rg8: return {GL_RG8};
    case F::rg16f: return {GL_RG16F};
    case F::rg16: return {GL_RG16};
    case F::rg32f: return {GL_RG32F};
    case F::rgba16f: return {GL_RGBA16F};
    case F::rgba16: return {GL_RGBA16};
    case F::rgba32f: return {GL_RGBA32F};
    case F::rgba32u: return {GL_RGBA32UI, GL_RGBA_INTEGER, GL_UNSIGNED_INT};
    case F::rgba32i: return {GL_RGBA32I, GL_RGBA_INTEGER, GL_INT};
    case F::rgb10a2: return {GL_RGB10_A2};
    case F::rg11b10f: return {GL_R11F_G11F_B10F};
    default: return {GLenum(srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8)};
    }
}

constexpr GLenum kFactors[] = {GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR,
                               GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA};
constexpr GLenum kBlends[] = {GL_FUNC_ADD, GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX};
constexpr GLenum kStencils[] = {GL_ZERO, GL_KEEP, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP};
constexpr GLenum kCompares[] = {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
constexpr GLenum kShapes[] = {GL_TRIANGLES, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP};

GLenum WrapOf(fx::texture_address_mode mode) {
    using A = fx::texture_address_mode;
    return mode == A::wrap ? GL_REPEAT : mode == A::mirror ? GL_MIRRORED_REPEAT : mode == A::border ? GL_CLAMP_TO_BORDER : GL_CLAMP_TO_EDGE;
}

GLuint MakeSampler(const fx::sampler &from, bool isWhole) {
    GLuint sampler = 0;
    glGenSamplers(1, &sampler);
    const int filter = isWhole ? 0 : int(from.filter);
    const bool smoothMips = filter & 1, magnify = filter & 4, minify = filter & 16;
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, magnify ? GL_LINEAR : GL_NEAREST);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, minify ? smoothMips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST
                                                                : smoothMips ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GLint(WrapOf(from.address_u)));
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GLint(WrapOf(from.address_v)));
    glSamplerParameterf(sampler, GL_TEXTURE_MIN_LOD, std::max(-1000.f, from.min_lod));
    glSamplerParameterf(sampler, GL_TEXTURE_MAX_LOD, std::min(1000.f, from.max_lod));
    glSamplerParameterf(sampler, GL_TEXTURE_LOD_BIAS, from.lod_bias);
    glSamplerParameteri(sampler, kSrgbDecode, from.srgb ? kDecode : kSkipDecode);
    return sampler;
}

std::string FirstLine(const std::string &text) { return text.substr(0, std::min<size_t>(text.find('\n'), 200)); }

GLuint MakeShader(GLenum kind, const std::string &text, std::string &problem) {
    const GLuint shader = glCreateShader(kind);
    const char *source = text.c_str();
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint worked = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &worked);
    if (worked) return shader;
    char log[1000] = {};
    glGetShaderInfoLog(shader, sizeof log, nullptr, log);
    problem = "it cannot run: OpenGL refuses it: " + FirstLine(log);
    glDeleteShader(shader);
    return 0;
}

GLuint FramebufferOf(GLenum target, GLuint texture) {
    GLuint framebuffer = 0;
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, texture, 0);
    return framebuffer;
}

void Copy(GLuint from, GLuint into, Size size) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, into);
    glBlitFramebuffer(0, 0, size.width, size.height, 0, 0, size.width, size.height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

void Rest() {
    for (const GLenum state : {GL_FRAMEBUFFER_SRGB, GL_STENCIL_TEST, GL_BLEND, GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_DITHER}) glDisable(state);
    glColorMask(true, true, true, true);
    glStencilMask(255);
}

unsigned Chance(unsigned long long picture, size_t place) {
    unsigned long long mixed = (picture * 1000003 + place + 1) * 0x9E3779B97F4A7C15ull;
    mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9ull;
    mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBull;
    return unsigned((mixed ^ (mixed >> 31)) & 0x7fffffff);
}

bool IsSrgb(const Loaded &loaded, const std::string &texture) {
    for (const File &file : loaded.files) {
        if (!file.program) continue;
        for (const fx::sampler &sampler : file.program->module.samplers)
            if (sampler.srgb && sampler.texture_name == texture) return true;
        for (const fx::technique &technique : file.program->module.techniques)
            for (const fx::pass &pass : technique.passes)
                if (pass.srgb_write_enable && std::find(std::begin(pass.render_target_names), std::end(pass.render_target_names), texture) != std::end(pass.render_target_names)) return true;
    }
    return false;
}

}

struct Canvas::Texture {
    GLuint id = 0, framebuffer = 0;
    int width = 0, height = 0, levels = 1;
    Format format{GL_RGBA8};
    std::string picture;
    bool isUnreadable = false;

    Texture(int w, int h, int mips, Format wanted) : width(w), height(h), levels(mips), format(wanted) {
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        for (int level = 0; level < levels; level++)
            glTexImage2D(GL_TEXTURE_2D, level, GLint(format.internal), std::max(1, w >> level), std::max(1, h >> level), 0, format.data, format.type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
        framebuffer = FramebufferOf(GL_TEXTURE_2D, id);
        Clear();
    }
    ~Texture() {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteTextures(1, &id);
    }
    Texture(const Texture &) = delete;

    void Clear() const {
        constexpr GLfloat kNothing[4] = {};
        constexpr GLint kZero[4] = {};
        constexpr GLuint kNone[4] = {};
        Rest();
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        if (format.type == GL_INT) glClearBufferiv(GL_COLOR, 0, kZero);
        else if (format.type == GL_UNSIGNED_INT) glClearBufferuiv(GL_COLOR, 0, kNone);
        else glClearBufferfv(GL_COLOR, 0, kNothing);
        Shrink();
    }
    void Shrink() const {
        glBindTexture(GL_TEXTURE_2D, id);
        if (levels > 1 && !format.IsWhole()) glGenerateMipmap(GL_TEXTURE_2D);
    }
    bool Load(const std::string &path) {
        platform::PictureFile file;
        if (!platform::Read(path, file)) return false;
        Texture whole(file.width, file.height, 1, {GL_RGBA8});
        glBindTexture(GL_TEXTURE_2D, whole.id);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, file.width, file.height, GL_RGBA, GL_UNSIGNED_BYTE, file.rgba.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, whole.framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        const bool isSame = file.width == width && file.height == height;
        glBlitFramebuffer(0, 0, file.width, file.height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, isSame ? GL_NEAREST : GL_LINEAR);
        picture = path;
        Shrink();
        return true;
    }
};

struct Canvas::Pass {
    fx::pass from;
    GLuint program = 0, framebuffer = 0, stencil = 0;
    std::vector<std::tuple<GLuint, GLuint, GLuint>> textures;
    std::vector<const Texture *> targets;
    int width = 0, height = 0;

    explicit Pass(fx::pass pass) : from(std::move(pass)) {}
    ~Pass() {
        glDeleteProgram(program);
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteRenderbuffers(1, &stencil);
    }
    Pass(const Pass &) = delete;
};

struct Canvas::Made {
    std::shared_ptr<const Program> program;
    std::vector<GLuint> samplers;
    std::map<std::string, std::vector<std::unique_ptr<Pass>>> techniques;
    std::map<std::string, std::string> problems;
    std::map<std::string, std::vector<double>> values;
    std::map<std::string, std::array<float, 2>> swings;
    std::vector<uint32_t> data;
    GLuint buffer = 0;

    explicit Made(std::shared_ptr<const Program> from) : program(std::move(from)) {}
    ~Made() {
        glDeleteBuffers(1, &buffer);
        glDeleteSamplers(GLsizei(samplers.size()), samplers.data());
    }
    Made(const Made &) = delete;

    void Put(const fx::uniform &uniform, const std::vector<double> &numbers, size_t element = 0) {
        const auto &type = uniform.type;
        const size_t rows = type.is_matrix() ? type.rows : 1, columns = type.is_matrix() ? type.cols : type.components();
        for (size_t i = 0; i < std::min<size_t>(numbers.size(), type.components()); i++) {
            const size_t place = uniform.offset / 4 + (element * rows + i / columns) * 4 + i % columns;
            if (place >= data.size()) return;
            const float fraction = float(numbers[i]);
            const int32_t whole = int32_t(std::clamp(numbers[i], -2147483648.0, 2147483647.0));
            const uint32_t natural = uint32_t(std::clamp(numbers[i], 0.0, 4294967295.0));
            if (type.is_floating_point() || type.is_matrix()) memcpy(&data[place], &fraction, 4);
            else if (type.is_boolean() || !type.is_signed()) data[place] = type.is_boolean() ? numbers[i] != 0 : natural;
            else memcpy(&data[place], &whole, 4);
        }
    }
    static std::vector<double> Numbers(const reshadefx::type &type, const reshadefx::constant &from) {
        std::vector<double> numbers;
        for (unsigned i = 0; i < std::min(16u, type.components()); i++)
            numbers.push_back(type.is_floating_point() ? from.as_float[i] : type.is_signed() ? from.as_int[i] : from.as_uint[i]);
        return numbers;
    }
};

Canvas::Canvas(Size size) : size_(size) {
    GLuint corners = 0;
    glGenVertexArrays(1, &corners);
    corners_ = corners;
    back_ = std::make_unique<Texture>(size.width, size.height, 1, Format{GL_SRGB8_ALPHA8});
    colorIn_ = std::make_unique<Texture>(size.width, size.height, 1, Format{GL_SRGB8_ALPHA8});
    depthIn_ = std::make_unique<Texture>(size.width, size.height, 1, Format{GL_R32F});
}
Canvas::~Canvas() {
    const GLuint corners = corners_;
    glDeleteVertexArrays(1, &corners);
}

void Canvas::MakeTextures(const Loaded &loaded) {
    std::set<std::string> needed;
    for (const File &file : loaded.files) {
        if (!file.program) continue;
        for (const fx::texture &from : file.program->module.textures) {
            if (from.type != fx::texture_type::texture_2d || !needed.insert(from.unique_name).second || !from.semantic.empty()) continue;
            const Format format = FormatOf(from.format, IsSrgb(loaded, from.unique_name));
            const int width = std::max(1, int(from.width)), height = std::max(1, int(from.height));
            const int most = 1 + int(std::floor(std::log2(std::max(width, height)))), levels = std::clamp(int(from.levels), 1, most);
            const auto path = file.program->pictures.find(from.unique_name);
            const std::string picture = path == file.program->pictures.end() ? "" : path->second;
            std::unique_ptr<Texture> &texture = textures_[from.unique_name];
            if (texture && texture->width == width && texture->height == height && texture->levels == levels && texture->format.internal == format.internal && texture->picture == picture) {
                if (texture->isUnreadable && texture->Load(picture)) texture->isUnreadable = false, made_.clear();
                continue;
            }
            made_.clear();
            texture = std::make_unique<Texture>(width, height, levels, format);
            texture->isUnreadable = !picture.empty() && !texture->Load(picture);
            texture->picture = picture;
        }
    }
    for (auto one = textures_.begin(); one != textures_.end();) {
        if (needed.count(one->first)) one++;
        else one = textures_.erase(one);
    }
}

std::unique_ptr<Canvas::Made> Canvas::Make(const File &file) {
    auto made = std::make_unique<Made>(file.program);
    const fx::effect_module &module = made->program->module;
    for (const fx::sampler &sampler : module.samplers) {
        const auto texture = textures_.find(sampler.texture_name);
        made->samplers.push_back(MakeSampler(sampler, texture != textures_.end() && texture->second->format.IsWhole()));
    }
    made->data.resize(std::max<size_t>(16, module.total_uniform_size) / 4 + 16);
    glGenBuffers(1, &made->buffer);
    return made;
}

std::string Canvas::MakePasses(Made &made, const std::string &name) {
    const fx::effect_module &module = made.program->module;
    const auto technique = std::find_if(module.techniques.begin(), module.techniques.end(), [&](const fx::technique &one) { return one.name == name; });
    std::vector<std::unique_ptr<Pass>> passes;
    std::map<std::string, GLuint> shaders;
    std::string problem;
    auto shaderOf = [&](const std::string &entry, GLenum kind) {
        GLuint &shader = shaders[entry];
        const auto text = made.program->shaders.find(entry);
        if (!shader && problem.empty() && text != made.program->shaders.end()) shader = MakeShader(kind, text->second.text, problem);
        return shader;
    };
    for (const fx::pass &from : technique->passes) {
        auto pass = std::make_unique<Pass>(from);
        pass->program = glCreateProgram();
        for (const GLuint shader : {shaderOf(from.vs_entry_point, GL_VERTEX_SHADER), from.ps_entry_point.empty() ? 0 : shaderOf(from.ps_entry_point, GL_FRAGMENT_SHADER)})
            if (shader) glAttachShader(pass->program, shader);
        if (!problem.empty()) break;
        glLinkProgram(pass->program);
        GLint worked = 0;
        glGetProgramiv(pass->program, GL_LINK_STATUS, &worked);
        if (!worked) {
            char log[1000] = {};
            glGetProgramInfoLog(pass->program, sizeof log, nullptr, log);
            problem = "it cannot run: OpenGL refuses it: " + FirstLine(log);
            break;
        }
        glUseProgram(pass->program);
        const GLuint block = glGetUniformBlockIndex(pass->program, "_Globals");
        if (block != GL_INVALID_INDEX) glUniformBlockBinding(pass->program, block, 0);
        for (const std::string &entry : {from.vs_entry_point, from.ps_entry_point}) {
            const auto shader = made.program->shaders.find(entry);
            if (shader == made.program->shaders.end()) continue;
            for (const auto &[sampler, unit] : shader->second.samplers) glUniform1i(glGetUniformLocation(pass->program, sampler.c_str()), unit);
        }
        for (const fx::sampler_binding &binding : from.sampler_bindings) {
            const std::string &texture = module.samplers[binding.index].texture_name;
            const auto known = textures_.find(texture);
            const auto &all = module.textures;
            const auto info = std::find_if(all.begin(), all.end(), [&](const fx::texture &one) { return one.unique_name == texture; });
            const bool isColor = info != all.end() && info->semantic == "COLOR", isDepth = info != all.end() && info->semantic == "DEPTH";
            const GLuint id = isColor ? colorIn_->id : isDepth ? depthIn_->id : known == textures_.end() ? 0 : known->second->id;
            pass->textures.push_back({binding.entry_point_binding, id, made.samplers[binding.index]});
            if (known != textures_.end() && known->second->isUnreadable) problem = "it needs the picture " + known->second->picture + ", which FragFX cannot read";
        }
        glGenFramebuffers(1, &pass->framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, pass->framebuffer);
        std::vector<GLenum> attachments;
        for (const std::string &target : from.render_target_names) {
            const auto texture = textures_.find(target);
            if (target.empty() || texture == textures_.end()) break;
            pass->targets.push_back(texture->second.get());
            attachments.push_back(GL_COLOR_ATTACHMENT0 + GLenum(attachments.size()));
        }
        if (pass->targets.empty()) attachments = {GL_COLOR_ATTACHMENT0};
        for (size_t i = 0; i < attachments.size(); i++)
            glFramebufferTexture2D(GL_FRAMEBUFFER, attachments[i], GL_TEXTURE_2D, pass->targets.empty() ? back_->id : pass->targets[i]->id, 0);
        pass->width = pass->targets.empty() ? size_.width : pass->targets[0]->width;
        pass->height = pass->targets.empty() ? size_.height : pass->targets[0]->height;
        const bool sharesStencil = from.stencil_enable && pass->width == size_.width && pass->height == size_.height;
        if (sharesStencil) {
            for (const auto &before : passes)
                if (before->stencil) pass->stencil = before->stencil;
            if (!pass->stencil) {
                glGenRenderbuffers(1, &pass->stencil);
                glBindRenderbuffer(GL_RENDERBUFFER, pass->stencil);
                glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size_.width, size_.height);
            }
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, pass->stencil);
        }
        glDrawBuffers(GLsizei(attachments.size()), attachments.data());
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) problem = "it cannot run: it draws into a kind of picture that this Mac cannot draw into";
        passes.push_back(std::move(pass));
        if (!problem.empty()) break;
    }
    for (const auto &[entry, shader] : shaders) glDeleteShader(shader);
    if (problem.empty()) made.techniques[name] = std::move(passes);
    return problem;
}

void Canvas::Use(const Loaded &loaded) {
    steps_.clear();
    problems_.clear();
    MakeTextures(loaded);
    std::vector<std::unique_ptr<Made>> now;
    for (const File &file : loaded.files) {
        if (!file.program || !file.problem.empty()) continue;
        const auto known = std::find_if(made_.begin(), made_.end(), [&](const auto &one) { return one && one->program == file.program; });
        now.push_back(known == made_.end() ? Make(file) : std::move(*known));
        now.back()->values.clear();
        for (const Setting &setting : file.settings) now.back()->values[setting.name] = setting.value;
    }
    made_ = std::move(now);
    for (const Effect &effect : loaded.effects) {
        const File *file = loaded.Of(effect);
        if (!effect.Works() || !file) continue;
        Made &made = **std::find_if(made_.begin(), made_.end(), [&](const auto &one) { return one->program == file->program; });
        if (!made.techniques.count(effect.name) && !made.problems.count(effect.name))
            if (const std::string problem = MakePasses(made, effect.name); !problem.empty()) made.problems[effect.name] = problem;
        const auto problem = made.problems.find(effect.name);
        if (problem == made.problems.end()) steps_.push_back({&made, effect.name});
        else problems_[effect.Id()] = problem->second;
    }
}

void Canvas::Forget() {
    for (const auto &[name, texture] : textures_)
        if (texture->picture.empty()) texture->Clear();
    for (const auto &made : made_) made->swings.clear();
}

void Canvas::Fill(Made &made, const Moment &moment) {
    const fx::effect_module &module = made.program->module;
    for (size_t place = 0; place < module.uniforms.size(); place++) {
        const fx::uniform &uniform = module.uniforms[place];
        const std::string source = TextOf(uniform.annotations, "source");
        auto note = [&](const char *name, double otherwise, int part = 0) { return NumberOf(uniform.annotations, name, otherwise, part); };
        if (source.empty()) {
            const auto value = made.values.find(uniform.name);
            if (value != made.values.end()) made.Put(uniform, value->second);
            else if (!uniform.has_initializer_value) continue;
            else if (!uniform.type.is_array()) made.Put(uniform, Made::Numbers(uniform.type, uniform.initializer_value));
            else
                for (size_t i = 0; i < uniform.initializer_value.array_data.size(); i++) made.Put(uniform, Made::Numbers(uniform.type, uniform.initializer_value.array_data[i]), i);
        } else if (source == "frametime") made.Put(uniform, {moment.step * 1000});
        else if (source == "framecount") made.Put(uniform, {uniform.type.is_boolean() ? double(moment.picture % 2 == 0) : double(moment.picture)});
        else if (source == "timer") made.Put(uniform, {moment.seconds * 1000});
        else if (source == "date") made.Put(uniform, {2000, 1, 1, std::floor(moment.seconds)});
        else if (source == "random") {
            const double least = note("min", 0), most = note("max", 0x7fffffff);
            made.Put(uniform, {least + std::fmod(double(Chance(moment.picture, place)), std::fabs(most - least) + 1)});
        } else if (source == "pingpong") {
            const float least = float(note("min", 0)), most = float(note("max", 1)), slow = float(note("smoothing", 0));
            const double from = note("step", 0), to = note("step", 0, 1);
            std::array<float, 2> &swing = made.swings.emplace(uniform.unique_name, std::array<float, 2>{0, 1}).first->second;
            float by = float(to == 0 ? from : from + std::fmod(double(Chance(moment.picture, place)), to - from + 1));
            const float left = swing[1] > 0 ? most - swing[0] : swing[0] - least;
            by = std::max(by - std::max(0.f, slow - left), 0.05f) * float(moment.step);
            swing[0] = std::clamp(swing[0] + swing[1] * by, least, most);
            if (swing[0] >= most) swing[1] = -1;
            else if (swing[0] <= least) swing[1] = 1;
            made.Put(uniform, {swing[0], swing[1]});
        } else if (source == "mousepoint") made.Put(uniform, {size_.width / 2.0, size_.height / 2.0});
        else if (source.rfind("bufready_", 0) == 0) made.Put(uniform, {1});
    }
    glBindBuffer(GL_UNIFORM_BUFFER, made.buffer);
    glBufferData(GL_UNIFORM_BUFFER, GLsizeiptr(made.data.size() * 4), made.data.data(), GL_STREAM_DRAW);
}

void Canvas::DrawPass(const Pass &pass) {
    const fx::pass &p = pass.from;
    Rest();
    glBindFramebuffer(GL_FRAMEBUFFER, pass.framebuffer);
    if (p.clear_render_targets) {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    if (p.srgb_write_enable) glEnable(GL_FRAMEBUFFER_SRGB);
    if (pass.stencil) {
        glEnable(GL_STENCIL_TEST);
        glStencilMask(p.stencil_write_mask);
        glStencilFunc(kCompares[size_t(p.stencil_comparison_func)], p.stencil_reference_value, p.stencil_read_mask);
        glStencilOp(kStencils[size_t(p.stencil_fail_op)], kStencils[size_t(p.stencil_depth_fail_op)], kStencils[size_t(p.stencil_pass_op)]);
    }
    for (size_t i = 0; i < std::max<size_t>(1, pass.targets.size()); i++) {
        const GLuint target = GLuint(i);
        const auto mask = p.render_target_write_mask[i];
        glColorMaski(target, mask & 1, mask & 2, mask & 4, (mask & 8) && !pass.targets.empty());
        if (!p.blend_enable[i]) continue;
        glEnablei(GL_BLEND, target);
        glBlendFuncSeparatei(target, kFactors[size_t(p.source_color_blend_factor[i])], kFactors[size_t(p.dest_color_blend_factor[i])],
                             kFactors[size_t(p.source_alpha_blend_factor[i])], kFactors[size_t(p.dest_alpha_blend_factor[i])]);
        glBlendEquationSeparatei(target, kBlends[size_t(p.color_blend_op[i])], kBlends[size_t(p.alpha_blend_op[i])]);
    }
    glViewport(0, 0, p.viewport_width ? GLsizei(p.viewport_width) : pass.width, p.viewport_height ? GLsizei(p.viewport_height) : pass.height);
    glUseProgram(pass.program);
    for (const auto &[unit, texture, sampler] : pass.textures) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, texture);
        glBindSampler(unit, sampler);
    }
    glDrawArrays(kShapes[size_t(p.topology)], 0, GLsizei(p.num_vertices));
    glActiveTexture(GL_TEXTURE0);
    if (p.generate_mipmaps)
        for (const Texture *target : pass.targets) target->Shrink();
}

void Canvas::DrawOnce(unsigned color, unsigned depth, const Moment &moment) {
    Rest();
    Copy(color, back_->framebuffer, size_);
    Copy(depth, depthIn_->framebuffer, size_);
    glBindVertexArray(corners_);
    for (const auto &made : made_) Fill(*made, moment);
    for (const Step &step : steps_) {
        bool isChanged = true, clearsStencil = true;
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, step.made->buffer);
        for (const auto &pass : step.made->techniques.at(step.technique)) {
            Rest();
            if (std::exchange(isChanged, false)) Copy(back_->framebuffer, colorIn_->framebuffer, size_);
            if (pass->stencil && std::exchange(clearsStencil, false)) {
                glBindFramebuffer(GL_FRAMEBUFFER, pass->framebuffer);
                glClearStencil(0);
                glClear(GL_STENCIL_BUFFER_BIT);
            }
            DrawPass(*pass);
            isChanged = pass->targets.empty();
        }
    }
    Rest();
}

void Canvas::Draw(unsigned color, unsigned depth, unsigned into, const Moment &moment) {
    Moment now = moment;
    if (moment.isFirst) {
        Forget();
        for (int i = 0; i < kWarmUp; i++) DrawOnce(color, depth, {(unsigned long long)(i), i * moment.step, moment.step, false, true});
    }
    now.picture += kWarmUp, now.seconds += kWarmUp * moment.step;
    DrawOnce(color, depth, now);
    Copy(back_->framebuffer, into, size_);
}

}
