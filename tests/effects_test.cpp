#include "../src/core/effects.h"
#include "../src/core/effectprogram.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

static int g_failed = 0;
static void Expect(const char *name, bool ok, const std::string &seen = "") {
    printf("%s %s%s\n", ok ? "PASS" : "FAIL", name, ok || seen.empty() ? "" : (": " + seen).c_str());
    g_failed += !ok;
}

static const std::string kFolder = std::filesystem::absolute("tests/effects").string();

static std::string ReadAll(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}

static effects::Loaded Load(const presets::Choice &choice, const std::vector<std::string> &folders = {}) {
    effects::Loaded loaded;
    std::string error;
    if (!effects::Load(choice, folders, {64, 32}, loaded, error)) printf("     %s\n", error.c_str());
    return loaded;
}

static std::string Names(const effects::Loaded &loaded) {
    std::string all;
    for (const effects::Effect &effect : loaded.effects) all += effect.name + (effect.on ? "+ " : "- ");
    return all;
}

static std::string ProblemOf(const effects::Loaded &loaded, const char *name) {
    for (const effects::Effect &effect : loaded.effects)
        if (effect.name == name) return effect.problem;
    return "not in the list";
}

static const effects::Setting *SettingOf(const effects::Loaded &loaded, const std::string &name) {
    for (const effects::File &file : loaded.files)
        for (const effects::Setting &setting : file.settings)
            if (setting.name == name) return &setting;
    return nullptr;
}

static std::string ValueOf(const effects::Loaded &loaded, const char *name) {
    const effects::Setting *setting = SettingOf(loaded, name);
    return setting ? effects::WriteValue(setting->value) : "none";
}

static bool Has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }

static std::string AllText(const effects::Program &program) {
    std::string all;
    for (const auto &[name, shader] : program.shaders) all += shader.text;
    return all;
}

static std::string Edit(presets::Choice &choice, const std::vector<std::string> &words) {
    std::string error;
    return effects::Edit(choice, Load(choice), words, error) ? "" : error.empty() ? "usage" : error;
}

static void TestPreset() {
    const effects::Loaded film = Load({kFolder + "/film.ini", {}, {}});
    Expect("effects are in the order of the preset, without those that are off and not there", Names(film) == "Half+ Picture- Add+ ", Names(film));
    Expect("values come from the preset", ValueOf(film, "Amount") == "0.3" && ValueOf(film, "Shade") == "1,0.5,0", ValueOf(film, "Amount") + " " + ValueOf(film, "Shade"));
    Expect("other values are the usual ones", ValueOf(film, "Mode") == "0" && ValueOf(film, "Swap") == "0");
    Expect("hidden settings are not told", !SettingOf(film, "Secret"));
    Expect("definitions of the preset are used", film.files.size() == 1 && film.files[0].program && Has(AllText(*film.files[0].program), "1.00000001e-01"));
    const effects::Setting *amount = SettingOf(film, "Amount"), *mode = SettingOf(film, "Mode"), *shade = SettingOf(film, "Shade"), *swap = SettingOf(film, "Swap");
    Expect("limits and texts of a setting", amount && amount->least == 0 && amount->most == 1 && amount->label == "How much" && amount->help == "Adds light");
    Expect("choices of a setting", mode && mode->choices == std::vector<std::string>{"Add", "Take away"} && mode->type == effects::Setting::Type::Whole);
    Expect("colors and switches", shade && shade->isColor && swap && swap->type == effects::Setting::Type::Switch);
    const effects::Loaded older = Load({kFolder + "/older.ini", {}, {}});
    Expect("an older preset names no files", Names(older) == "Add+ Half+ Nobody+ " && older.effects[0].file == "Add.fx" && ValueOf(older, "Amount") == "0.7", Names(older));
    Expect("a second look finds the same files", Names(Load({kFolder + "/older.ini", {}, {}})) == Names(older));
    Expect("an effect that no file has", Has(ProblemOf(older, "Nobody"), "no effect file has it"), ProblemOf(older, "Nobody"));
}

static void TestProblems() {
    const effects::Loaded all = Load({kFolder + "/problems.ini", {}, {}});
    Expect("a missing include is named", Has(ProblemOf(all, "Needs"), "NotThere.fxh") && Has(ProblemOf(all, "Needs"), kFolder.c_str()), ProblemOf(all, "Needs"));
    Expect("a broken file is named with the line", Has(ProblemOf(all, "Broken"), "line 3 of Broken.fx") && Has(ProblemOf(all, "Broken"), "unknownThing"), ProblemOf(all, "Broken"));
    Expect("compute shaders", Has(ProblemOf(all, "Counts"), "compute shaders"), ProblemOf(all, "Counts"));
    Expect("another effect of the same file works", ProblemOf(all, "Plain").empty(), ProblemOf(all, "Plain"));
    Expect("a picture that is there", ProblemOf(all, "Picture").empty(), ProblemOf(all, "Picture"));
    Expect("a missing picture is named", Has(ProblemOf(all, "NoPicture"), "Gone.png"), ProblemOf(all, "NoPicture"));
    Expect("a missing file is named", Has(ProblemOf(all, "Lost"), "Lost.fx") && Has(ProblemOf(all, "Lost"), "none of these folders"), ProblemOf(all, "Lost"));
    Expect("a file without the effect", Has(ProblemOf(all, "Wrong"), "Add.fx has no effect"), ProblemOf(all, "Wrong"));
    Expect("the others work", ProblemOf(all, "Half").empty());
    Expect("every problem is told", effects::Problems(all).size() == 6, std::to_string(effects::Problems(all).size()));
    effects::Loaded none;
    std::string error;
    Expect("a missing preset", !effects::Load({kFolder + "/gone.ini", {}, {}}, {}, {}, none, error) && Has(error, "gone.ini"), error);
    Expect("a file that is not a preset", !effects::Load({kFolder + "/other/ReShade.ini", {}, {}}, {}, {}, none, error) && Has(error, "not a preset"), error);
}

static void TestChanges() {
    presets::Choice choice{kFolder + "/film.ini", {}, {}};
    Expect("switch an effect off", Edit(choice, {"half", "off"}).empty() && Names(Load(choice)) == "Half- Picture- Add+ ", Names(Load(choice)));
    Expect("switch another one on", Edit(choice, {"Picture@Pictures.fx", "on"}).empty() && Names(Load(choice)) == "Half- Picture+ Add+ ", Names(Load(choice)));
    Expect("an effect can be named by its label", Edit(choice, {"Add light", "amount", "0.5"}).empty() && ValueOf(Load(choice), "Amount") == "0.5", ValueOf(Load(choice), "Amount"));
    Expect("a value with several numbers", Edit(choice, {"Add", "Shade", "0,0.25,1"}).empty() && ValueOf(Load(choice), "Shade") == "0,0.25,1");
    Expect("a choice by its name", Edit(choice, {"Add", "Mode", "take away"}).empty() && ValueOf(Load(choice), "Mode") == "1");
    Expect("a switch", Edit(choice, {"Add", "Swap", "on"}).empty() && ValueOf(Load(choice), "Swap") == "1");
    Expect("too much", Has(Edit(choice, {"Add", "Amount", "1.5"}), "from 0 to 1"), Edit(choice, {"Add", "Amount", "1.5"}));
    Expect("not enough numbers", Has(Edit(choice, {"Add", "Shade", "1,1"}), "3 numbers"));
    Expect("an unknown setting", Has(Edit(choice, {"Add", "Nothing", "1"}), "Amount, Shade, Mode, Swap"), Edit(choice, {"Add", "Nothing", "1"}));
    Expect("an unknown effect", Has(Edit(choice, {"Nothing", "on"}), "Half, Picture, Add"));
    presets::Choice off{kFolder + "/film.ini", {}, {{"Half@Add.fx", "", "off"}, {"Add@Add.fx", "", "off"}}};
    Expect("settings of an effect that is off", Has(Edit(off, {"Add", "Amount", "1"}), "on first"), Edit(off, {"Add", "Amount", "1"}));
    Expect("not a command", Edit(choice, {"Add"}) == "usage" && Edit(choice, {"Add", "maybe"}) == "usage");
    std::vector<presets::Change> read;
    for (const presets::Change &change : choice.changes) {
        presets::Change one;
        if (presets::ReadChange(presets::Write(change), one)) read.push_back(one);
    }
    Expect("changes are written and read again", read == choice.changes && read.size() == 6, std::to_string(read.size()));
    presets::Change typed;
    const bool isRead = presets::ReadChange("Add.fx Swap on", typed);
    Expect("a switch can be written as on", isRead && ValueOf(Load({kFolder + "/film.ini", {}, {typed}}), "Swap") == "1", typed.effect + "|" + typed.setting);
    Expect("an effect needs its file", !presets::ReadChange("Half off", typed));
    presets::Choice back = choice;
    Expect("back to the preset", Edit(back, {"Add", "Amount", "default"}).empty() && ValueOf(Load(back), "Amount") == "0.3");

    const std::string before = ReadAll(choice.preset), folder = std::filesystem::temp_directory_path().string() + "/fragfx-effects-" + std::to_string(getpid());
    std::filesystem::create_directory(folder);
    effects::Saved saved;
    std::string error;
    Expect("save elsewhere", effects::Save(choice, {}, folder + "/mine.ini", saved, error) && saved.folder == kFolder + "/reshade-shaders", saved.folder);
    std::ofstream(folder + "/mine.ini") << saved.text;
    const effects::Loaded again = Load({folder + "/mine.ini", {}, {}}, {saved.folder}), now = Load(choice);
    Expect("a saved preset is the same", Names(again) == Names(now) && ValueOf(again, "Amount") == "0.5" && ValueOf(again, "Shade") == "0,0.25,1" && ValueOf(again, "Mode") == "1" && ValueOf(again, "Swap") == "1", Names(again));
    Expect("other lines stay", Has(saved.text, "PreprocessorDefinitions=STEP=0.1") && Has(saved.text, "KeyAmount=0,0,0,0"));
    Expect("the opened preset is as before", ReadAll(choice.preset) == before);
    std::filesystem::remove_all(folder);
}

static void TestFolders() {
    const std::string folder = std::filesystem::temp_directory_path().string() + "/fragfx-folders-" + std::to_string(getpid());
    std::filesystem::create_directories(folder + "/presets/mine");
    std::filesystem::copy(kFolder + "/reshade-shaders/Shaders", folder + "/presets/mine");
    std::ofstream(folder + "/presets/film.ini") << "Techniques=Half@Add.fx\n";
    const presets::Choice choice{folder + "/presets/film.ini", {}, {}};
    Expect("folders beside the preset are not searched", Has(ProblemOf(Load(choice), "Half"), "none of these folders"));
    for (const std::string &added : {folder + "/presets", folder}) Expect("until they are added", ProblemOf(Load(choice, {added}), "Half").empty(), ProblemOf(Load(choice, {added}), "Half"));
    std::filesystem::remove_all(folder);
}

static void TestCorrectedInclude() {
    const std::string folder = std::filesystem::temp_directory_path().string() + "/fragfx-include-" + std::to_string(getpid()), include = folder + "/Value.fxh";
    std::filesystem::create_directory(folder);
    std::filesystem::copy(kFolder + "/reshade-shaders/Shaders/Own.fxh", folder);
    std::ofstream(folder + "/one.ini") << "Techniques=One@One.fx\n";
    std::ofstream(folder + "/One.fx") << "#include \"Own.fxh\"\n#include \"Value.fxh\"\nfloat4 Show(float4 position : SV_Position) : SV_Target { return VALUE; }\n"
                                        "technique One { pass { VertexShader = Corners; PixelShader = Show; } }\n";
    std::ofstream(include) << "#define VALUE unknownThing\n";
    const presets::Choice choice{folder + "/one.ini", {}, {}};
    Expect("a wrong include is told", Has(ProblemOf(Load(choice), "One"), "unknownThing"));
    std::ofstream(include) << "#define VALUE 0.5\n";
    std::filesystem::last_write_time(include, std::filesystem::last_write_time(include) + std::chrono::seconds(1));
    const effects::Loaded corrected = Load(choice), again = Load(choice);
    Expect("a corrected include is read again", ProblemOf(corrected, "One").empty(), ProblemOf(corrected, "One"));
    Expect("the same files are compiled once", corrected.files[0].program == again.files[0].program);
    std::filesystem::remove_all(folder);
}

static void TestEffectsWithoutFiles() {
    const std::string folder = std::filesystem::temp_directory_path().string() + "/fragfx-names-" + std::to_string(getpid());
    std::filesystem::create_directory(folder);
    std::ofstream(folder + "/One.fx") << "techniques Wrong {}\nmytechnique Wrong {}\ntechnique11\n\tFirst<ui_label = \"x\";>{}\ntechnique Second{} technique";
    std::ofstream(folder + "/Two.fx") << "technique Second {}\ntechnique10 Third_3 {}";
    std::ofstream(folder + "/a.ini") << "Techniques=First\n";
    const auto found = presets::Files(folder + "/a.ini", {}).FilesOfEffects();
    Expect("finds the files of effects", found.size() == 3 && found.at("First") == "One.fx" && found.count("Second") && found.at("Third_3") == "Two.fx", std::to_string(found.size()));
    const std::string many = folder + "/reshade-shaders";
    std::filesystem::create_directory(many);
    for (int i = 0; i < 300; i++) std::ofstream(many + "/" + std::to_string(i) + ".fx") << std::string(12000, ' ') + "technique T" + std::to_string(i) + " {}";
    const auto began = std::chrono::steady_clock::now();
    const size_t count = presets::Files(folder + "/a.ini", {}).FilesOfEffects().size();
    const auto took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    Expect("also in many files, without a long wait", count == 303 && took < 1, std::to_string(count) + " in " + std::to_string(took));
    printf("     300 files took %.3f s\n", took);
    std::filesystem::remove_all(folder);
}

static void TestText() {
    const std::string in = "#version 430\nstruct S\n{\n\tfloat a;\n\tvec3 b;\n};\nlayout(std140, column_major, binding = 0) uniform _Globals {\nfloat V_x;\nvec2 V_y;\n};\n"
                           "layout(binding = 3) uniform sampler2D V_s;\nlayout(location = 0) in vec2 _in_T;\nvoid main()\n{\n\tfloat _1 = 1.0;\n\tfloat _2[2];\n\tS _3;\n\tmat4x3 _4;\n"
                           "\tvec3 _5 = _1.xxx + _2[int(_1)].xyz + _3.a.xxx + _3.b.xyz + V_x.xxx + float(_1.x).xxx + _4[1].xyz + V_y.x.xxx;\n\t_1.x = 1.5e-3;\n}\n";
    const effects::Shader out = effects::ToOpenGl41(in, false);
    Expect("numbers become vectors",
           Has(out.text, "vec3 _5 = vec3(_1) + vec3(_2[int(_1)]) + vec3(_3.a) + _3.b.xyz + vec3(V_x) + vec3(float(_1)) + _4[1].xyz + vec3(V_y.x);\n\t_1 = 1.5e-3;"), out.text);
    Expect("places are kept aside", out.samplers.size() == 1 && out.samplers[0].first == "V_s" && out.samplers[0].second == 3 && !Has(out.text, "binding"));
    Expect("one name between the shaders", Has(out.text, "layout(location = 0) in vec2 _between_T") && Has(out.text, "#version 410 core"));
}

int main() {
    TestPreset();
    TestProblems();
    TestChanges();
    TestFolders();
    TestCorrectedInclude();
    TestEffectsWithoutFiles();
    TestText();
    printf("%s\n", g_failed ? "SOME TESTS FAILED" : "ALL TESTS PASSED");
    return g_failed != 0;
}
