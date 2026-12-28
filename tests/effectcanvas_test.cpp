#include "../src/core/effectcanvas.h"
#include "../src/core/effectprogram.h"
#include "../src/core/opengl4.h"
#include "../src/platform/second_opengl.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>

using Color = std::array<int, 3>;

static constexpr effects::Size kSize{64, 32};
static int g_failed = 0;
static const std::string kFolder = std::filesystem::absolute("tests/effects").string();
static std::string g_work;

static void Expect(const char *name, bool ok, const std::string &seen = "") {
    printf("%s %s%s\n", ok ? "PASS" : "FAIL", name, ok || seen.empty() ? "" : (": " + seen).c_str());
    g_failed += !ok;
}

static std::string Text(const Color &c) { return std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]); }
static bool IsNear(const Color &a, const Color &b, int by = 1) { return abs(a[0] - b[0]) <= by && abs(a[1] - b[1]) <= by && abs(a[2] - b[2]) <= by; }

struct Sheet {
    GLuint texture = 0, framebuffer = 0;
    effects::Size size;
    explicit Sheet(effects::Size of, GLenum format = GL_RGBA8) : size(of) {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GLint(format), size.width, size.height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    }
    void Fill(float r, float g, float b) const {
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glClearColor(r, g, b, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    void Scatter() const {
        glEnable(GL_SCISSOR_TEST);
        for (int y = 0; y < size.height; y += 20)
            for (int x = 0; x < size.width; x += 20) {
                glScissor(x, y, 20, 20);
                Fill(float(x) / float(size.width), float(y) / float(size.height), float((x * 7 + y * 3) % 100) / 100);
            }
        glDisable(GL_SCISSOR_TEST);
    }
    std::vector<unsigned char> All() const {
        std::vector<unsigned char> all(size_t(size.width * size.height * 4));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glReadPixels(0, 0, size.width, size.height, GL_RGBA, GL_UNSIGNED_BYTE, all.data());
        return all;
    }
    Color At(int x, int fromTop) const {
        unsigned char pixel[4];
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glReadPixels(x, fromTop, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        return {pixel[0], pixel[1], pixel[2]};
    }
};

static effects::Loaded LoadText(const std::string &preset, effects::Size size, const std::vector<std::string> &folders) {
    const std::string path = g_work + "/preset.ini";
    std::ofstream(path) << preset;
    effects::Forget();
    effects::Loaded loaded;
    std::string error;
    if (!effects::Load({path, {}, {}}, folders, size, loaded, error)) printf("     %s\n", error.c_str());
    return loaded;
}

struct Stage {
    Sheet color, depth, out;
    effects::Canvas canvas;
    explicit Stage(effects::Size size) : color(size), depth(size, GL_R32F), out(size), canvas(size) {
        color.Fill(0.2f, 0.4f, 0.6f);
        depth.Fill(0.25f, 0, 0);
    }
    Color Draw(const std::string &preset, const effects::Moment &moment = {}) {
        const effects::Loaded loaded = LoadText(preset, color.size, {kFolder + "/reshade-shaders"});
        for (const std::string &problem : effects::Problems(loaded)) printf("     %s\n", problem.c_str());
        canvas.Use(loaded);
        for (const auto &[name, problem] : canvas.Problems()) printf("     %s: %s\n", name.c_str(), problem.c_str());
        return Again(moment);
    }
    Color Again(const effects::Moment &moment) {
        canvas.Draw(color.framebuffer, depth.framebuffer, out.framebuffer, moment);
        return out.At(3, 3);
    }
};

static void Check(const char *name, const Color &seen, const Color &right) { Expect(name, IsNear(seen, right), Text(seen) + " instead of " + Text(right)); }

static void TestColors() {
    Stage stage(kSize);
    Check("nothing on", stage.Draw("Techniques=\n"), {51, 102, 153});
    Check("one effect", stage.Draw("Techniques=Half@Add.fx\n"), {26, 51, 77});
    Check("a value of the preset", stage.Draw("Techniques=Add@Add.fx\n[Add.fx]\nAmount=0.4\n"), {153, 204, 255});
    Check("a color, a choice and a switch", stage.Draw("Techniques=Add@Add.fx\n[Add.fx]\nAmount=0.2\nShade=1,0.5,0\nMode=1\nSwap=1\n"), {102, 76, 51});
    Check("the order counts", stage.Draw("Techniques=Half@Add.fx,Add@Add.fx\n[Add.fx]\nAmount=0.4\n"), {128, 153, 179});
    Check("the other order", stage.Draw("Techniques=Add@Add.fx,Half@Add.fx\n[Add.fx]\nAmount=0.4\n"), {77, 102, 128});
    Check("a list as a setting inside", stage.Draw("Techniques=Sum@Passes.fx\n"), {51, 77, 102});
    Check("blending", stage.Draw("Techniques=Mixed@Passes.fx\n"), {153, 51, 77});
    Check("blending with linear light", stage.Draw("Techniques=Linear@Passes.fx\n"), {190, 73, 111});
    Check("the distance", stage.Draw("Techniques=Far@Passes.fx\n"), {64, 64, 64});
    stage.Draw("Techniques=Place@Passes.fx\n");
    Check("the top is the first row", stage.out.At(0, 0), {2, 4, 0});
    Check("the bottom is the last row", stage.out.At(63, 31), {253, 251, 0});
    stage.Draw("Techniques=Cut@Passes.fx\n");
    Check("stencil inside", stage.out.At(5, 5), {255, 0, 0});
    Check("stencil outside", stage.out.At(60, 5), {51, 102, 153});
}

static void TestTextures() {
    Stage stage(kSize);
    glBindFramebuffer(GL_FRAMEBUFFER, stage.color.framebuffer);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 32, 32);
    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    Check("smaller sizes of a texture", stage.Draw("Techniques=Blurred@Passes.fx\n"), {153, 179, 204});
    stage.Draw("Techniques=Picture@Pictures.fx\n");
    for (const auto &[x, y] : {std::pair{0, 0}, {3, 0}, {1, 3}, {2, 2}})
        Check("a picture from a file", stage.out.At(x * 16 + 8, y * 8 + 4), {x * 80, y * 80, (x + y) % 2 * 255});
}

static void TestUnreadablePicture() {
    Stage stage(kSize);
    std::ofstream(g_work + "/Wrong.png") << "not a picture";
    std::ofstream(g_work + "/Wrong.fx") << "#include \"Own.fxh\"\ntexture Wrong < source = \"Wrong.png\"; > { Width = 4; Height = 4; };\nsampler WrongSampler { Texture = Wrong; };\n"
                                          "float3 Show(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(WrongSampler, at).rgb; }\n"
                                          "technique Wrong { pass { VertexShader = Corners; PixelShader = Show; } }\n";
    Check("an effect without its picture is left out", stage.Draw("Techniques=Wrong@Wrong.fx,Half@Add.fx\n"), {26, 51, 77});
    const auto &problems = stage.canvas.Problems();
    Expect("and the picture is named", problems.size() == 1 && problems.begin()->second.find("Wrong.png") != std::string::npos);
    std::filesystem::copy_file("tests/effects/reshade-shaders/Textures/Colors.png", g_work + "/Wrong.png", std::filesystem::copy_options::overwrite_existing);
    stage.Draw("Techniques=Wrong@Wrong.fx\n");
    Expect("until somebody corrects the picture", stage.canvas.Problems().empty());
}

static void TestTime() {
    Stage stage(kSize);
    const std::string preset = "Techniques=Runs@Passes.fx\n";
    Check("the first picture starts anew", stage.Draw(preset, {0, 0, 0.1, true}), {61, 60, 60});
    Check("the next picture", stage.Again({1, 0.1, 0.1, false}), {62, 61, 61});
    Check("a value keeps what was collected", stage.Draw(preset, {2, 0.2, 0.1, false}), {63, 62, 62});
    Check("a second recording is the same", stage.Draw(preset, {0, 0, 0.1, true}), {61, 60, 60});
    std::vector<Color> first, second;
    for (std::vector<Color> *run : {&first, &second}) {
        run->push_back(stage.Draw("Techniques=Chances@Passes.fx\n", {0, 0, 0.1, true}));
        for (unsigned i = 1; i < 12; i++) run->push_back(stage.Again({i, i * 0.1, 0.1, false}));
    }
    Expect("chance is the same in both", first == second);
    Expect("chance changes", first[0][0] != first[1][0] || first[1][0] != first[2][0]);
    Expect("a value that swings", first[2][1] != first[6][1] && first[1][1] >= 0);
}

static std::string EffectsOf(const std::string &file, effects::Size size, const std::vector<std::string> &folders) {
    std::string all = "Techniques=";
    for (const effects::File &one : LoadText("Techniques=Any@" + file + "\n", size, folders).files)
        if (one.program)
            for (const auto &technique : one.program->module.techniques) all += technique.name + "@" + file + ",";
    return all + "\n";
}

static int RunCollection(const std::vector<std::string> &folders) {
    constexpr effects::Size size{640, 360};
    Stage stage(size);
    stage.color.Scatter();
    stage.depth.Scatter();
    const std::vector<unsigned char> before = stage.color.All();
    int files = 0, works = 0;
    for (const auto &entry : std::filesystem::recursive_directory_iterator(folders[0])) {
        if (entry.path().extension() != ".fx") continue;
        const effects::Loaded loaded = LoadText(EffectsOf(entry.path().filename().string(), size, folders), size, folders);
        stage.canvas.Use(loaded);
        stage.Again({0, 0, 1.0 / 60, true});
        const GLenum problem = glGetError();
        std::string told;
        for (const std::string &one : effects::Problems(loaded)) told += "\n     " + one;
        for (const auto &[name, one] : stage.canvas.Problems()) told += "\n     " + name + ": " + one;
        if (problem) told += "\n     OpenGL error " + std::to_string(problem);
        if (loaded.effects.empty()) told += "\n     no effects";
        files++, works += told.empty();
        const std::vector<unsigned char> after = stage.out.All();
        size_t changed = 0;
        for (size_t i = 0; i < before.size(); i++) changed += i % 4 != 3 && before[i] != after[i];
        printf("%s %s changes %zu%%%s\n", told.empty() ? "works" : "PROBLEM", entry.path().filename().c_str(), changed * 400 / 3 / before.size(), told.c_str());
    }
    printf("%d of %d files work\n", works, files);
    return 0;
}

int main(int count, char **words) {
    const platform::SecondOpenGl opengl;
    if (!platform::SecondOpenGl::IsThere()) return printf("SKIPPED: no OpenGL 4.1\n"), 0;
    g_work = std::filesystem::temp_directory_path().string() + "/fragfx-canvas-" + std::to_string(getpid());
    std::filesystem::create_directory(g_work);
    if (count > 1) return RunCollection({words + 1, words + count});
    TestColors();
    TestTextures();
    TestUnreadablePicture();
    TestTime();
    Expect("OpenGL has no complaints", glGetError() == GL_NO_ERROR);
    std::filesystem::remove_all(g_work);
    printf("%s\n", g_failed ? "SOME TESTS FAILED" : "ALL TESTS PASSED");
    return g_failed != 0;
}
