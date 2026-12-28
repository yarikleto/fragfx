#include "effects.h"
#include "effect_codegen.hpp"
#include "effect_parser.hpp"
#include "effect_preprocessor.hpp"
#include "effectprogram.h"
#include "looks.h"
#include "text.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <regex>
#include <sstream>

namespace effects {
namespace {

namespace fx = reshadefx::effect;
using presets::Choice;
using presets::Files;
using presets::Preset;
using Clock = std::chrono::steady_clock;
using Notes = std::vector<fx::annotation>;
using Definitions = std::vector<std::pair<std::string, std::string>>;

constexpr const char *kReShadeVersion = "60500", *kOpenGl41 = "82176";
constexpr const char *kOlderNames = "#define tex2Doffset(s, coords, offset) tex2D(s, coords, offset)\n"
                                    "#define tex2Dlodoffset(s, coords, offset) tex2Dlod(s, coords, offset)\n"
                                    "#define tex2Dgather(s, t, c) tex2Dgather##c(s, t)\n"
                                    "#define tex2Dgatheroffset(s, t, o, c) tex2Dgather##c(s, t, o)\n"
                                    "#define tex2Dgather0 tex2DgatherR\n#define tex2Dgather1 tex2DgatherG\n"
                                    "#define tex2Dgather2 tex2DgatherB\n#define tex2Dgather3 tex2DgatherA\n";
constexpr auto kLookAgainAfter = std::chrono::seconds(3);
constexpr size_t kMostPrograms = 64, kMostOpened = 16;

std::string Missing(const std::string &what, const Files &files) { return what + ", which is in none of these folders: " + files.Searched(); }

std::string Explain(const std::string &errors, const Files &files) {
    static const std::regex line("(.*)\\((\\d+), \\d+\\): (?:preprocessor )?error(?: X\\d+)?: (.*)"), include("could not open included file '(.*)'");
    std::istringstream in(errors);
    std::smatch part, name;
    for (std::string one; std::getline(in, one);) {
        if (!std::regex_match(one, part, line)) continue;
        const std::string problem = part[3];
        if (std::regex_match(problem, name, include)) return Missing("it needs the file " + name[1].str(), files);
        return "it cannot run: line " + part[2].str() + " of " + std::filesystem::path(part[1].str()).filename().string() + ": " + problem;
    }
    return "it cannot run: " + (errors.empty() ? "unknown problem" : errors.substr(0, 200));
}

bool IsTextureUsed(const fx::effect_module &module, const fx::technique &technique, const std::string &texture) {
    return std::any_of(technique.passes.begin(), technique.passes.end(), [&](const fx::pass &pass) {
        return std::any_of(pass.texture_bindings.begin(), pass.texture_bindings.end(), [&](const fx::texture_binding &binding) {
            return module.samplers[binding.index].texture_name == texture;
        });
    });
}

std::string ProblemOf(const fx::technique &technique, Program &program, const Files &files) {
    for (const fx::pass &pass : technique.passes)
        if (!pass.cs_entry_point.empty()) return "it needs compute shaders, which a Mac does not have";
    for (const fx::texture &texture : program.module.textures) {
        if (texture.type != fx::texture_type::texture_2d && IsTextureUsed(program.module, technique, texture.unique_name))
            return "it needs a kind of texture that FragFX does not have yet";
        const std::string source = TextOf(texture.annotations, "source");
        if (source.empty()) continue;
        const std::string path = files.Find(source);
        if (!path.empty()) program.pictures[texture.unique_name] = path;
        else if (IsTextureUsed(program.module, technique, texture.unique_name)) return Missing("it needs the picture " + source, files);
    }
    return "";
}

std::string Changed(const std::string &path) {
    std::error_code problem;
    const auto time = std::filesystem::last_write_time(path, problem);
    return path + "|" + (problem ? std::string() : std::to_string((long long)(time.time_since_epoch().count())));
}

bool HasSameIncludes(const Program &program) {
    return std::all_of(program.includes.begin(), program.includes.end(), [](const auto &include) { return Changed(include.first) == include.second; });
}

std::shared_ptr<const Program> Compile(const std::string &path, const Files &files, const Definitions &definitions, Size size) {
    auto program = std::make_shared<Program>();
    reshadefx::preprocessor source;
    const std::string width = std::to_string(size.width), height = std::to_string(size.height);
    const Definitions own = {{"__RESHADE__", kReShadeVersion}, {"__RESHADE_PERMUTATION__", "0"}, {"__RESHADE_PERFORMANCE_MODE__", "0"},
                             {"__VENDOR__", "0"}, {"__DEVICE__", "0"}, {"__RENDERER__", kOpenGl41}, {"__APPLICATION__", "0"},
                             {"BUFFER_WIDTH", width}, {"BUFFER_HEIGHT", height}, {"BUFFER_RCP_WIDTH", "(1.0 / BUFFER_WIDTH)"},
                             {"BUFFER_RCP_HEIGHT", "(1.0 / BUFFER_HEIGHT)"}, {"BUFFER_COLOR_SPACE", "1"}, {"BUFFER_COLOR_FORMAT", "28"},
                             {"BUFFER_COLOR_BIT_DEPTH", "8"}, {"RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN", "0"}, {"RESHADE_DEPTH_INPUT_IS_REVERSED", "0"},
                             {"RESHADE_DEPTH_INPUT_IS_MIRRORED", "0"}, {"RESHADE_DEPTH_INPUT_IS_LOGARITHMIC", "0"}};
    for (const Definitions *list : {&own, &definitions})
        for (const auto &[name, value] : *list) source.add_macro_definition(name, value.empty() ? "1" : value);
    source.add_include_path(std::filesystem::path(path).parent_path());
    for (const std::string &folder : files.Folders()) source.add_include_path(folder);
    source.append_string(kOlderNames);
    const bool isRead = source.append_file(path);
    for (const std::filesystem::path &include : source.included_files()) program->includes[include.string()] = Changed(include.string());
    if (!isRead) return program->problem = Explain(source.errors(), files), program;
    reshadefx::parser parser;
    parser.set_codegen_glsl(false, false, false, false, true);
    if (!parser.parse(source.output())) return program->problem = Explain(parser.errors(), files), program;
    const reshadefx::codegen *code = parser.output();
    program->module = code->module();
    for (const auto &[name, kind] : program->module.entry_points) {
        std::string text, ignored;
        if (kind != reshadefx::shader_type::compute && code->assemble_code_for_entry_point(name, text, ignored, ignored))
            program->shaders[name] = ToOpenGl41(text, kind == reshadefx::shader_type::vertex);
    }
    for (const fx::technique &technique : program->module.techniques) program->problems[technique.name] = ProblemOf(technique, *program, files);
    return program;
}

template <typename Key, typename Value> class Recent {
public:
    explicit Recent(size_t most) : most_(most) {}
    Value *Find(const Key &key) {
        const auto found = std::find_if(all_.begin(), all_.end(), [&](const auto &one) { return one.first == key; });
        if (found == all_.end()) return nullptr;
        std::rotate(found, found + 1, all_.end());
        return &all_.back().second;
    }
    Value &Put(const Key &key, Value value) {
        all_.erase(std::remove_if(all_.begin(), all_.end(), [&](const auto &one) { return one.first == key; }), all_.end());
        if (all_.size() == most_) all_.erase(all_.begin());
        return all_.emplace_back(key, std::move(value)).second;
    }
    void Clear() { all_.clear(); }

private:
    size_t most_;
    std::vector<std::pair<Key, Value>> all_;
};

struct Opened {
    Preset preset;
    Files files;
    std::optional<std::map<std::string, std::string>> filesOfEffects;
    Clock::time_point when;
    int version = 0;
    bool isComplete = true;
};

std::recursive_mutex g_mutex;
Recent<std::string, Opened> g_opened(kMostOpened);
Recent<std::string, std::shared_ptr<const Program>> g_programs(kMostPrograms);

std::vector<std::string> AllFolders(const Choice &choice, const std::vector<std::string> &more) {
    std::vector<std::string> all = choice.folders;
    all.insert(all.end(), more.begin(), more.end());
    return all;
}

Opened *Open(const Choice &choice, const std::vector<std::string> &moreFolders, std::string &error) {
    const std::vector<std::string> folders = AllFolders(choice, moreFolders);
    std::string key = Changed(choice.preset);
    for (const std::string &folder : folders) key += "|" + folder;
    Opened *known = g_opened.Find(key);
    if (known && (known->isComplete || Clock::now() - known->when < kLookAgainAfter)) return known;
    const Files files(choice.preset, folders);
    if (known && known->files == files) return known->when = Clock::now(), known->filesOfEffects.reset(), known;
    static int versions = 0;
    Opened opened;
    if (!opened.preset.Read(choice.preset, error)) return nullptr;
    opened.files = files;
    opened.when = Clock::now();
    opened.version = ++versions;
    return &g_opened.Put(key, std::move(opened));
}

Definitions DefinitionsFor(const Preset &preset, const std::string &file) {
    Definitions all;
    for (const std::string &section : {file, std::string()})
        for (const std::string &one : presets::Split(preset.Value(section, "PreprocessorDefinitions").value_or(""))) {
            const size_t equals = std::min(one.find('='), one.size());
            all.push_back({one.substr(0, equals), equals < one.size() ? one.substr(equals + 1) : ""});
        }
    return all;
}

std::shared_ptr<const Program> ProgramOf(const std::string &path, const Opened &opened, const Definitions &definitions, Size size) {
    std::string key = Changed(path) + "|" + std::to_string(size.width) + "x" + std::to_string(size.height) + "|" + std::to_string(opened.version);
    for (const auto &[name, value] : definitions) key += "|" + name + "=" + value;
    if (const auto *known = g_programs.Find(key); known && HasSameIncludes(**known)) return *known;
    std::shared_ptr<const Program> program;
    try {
        program = Compile(path, opened.files, definitions, size);
    } catch (const std::exception &problem) {
        auto failed = std::make_shared<Program>();
        failed->problem = std::string("it cannot run: ") + problem.what();
        program = failed;
    }
    return g_programs.Put(key, program);
}

std::vector<double> ReadValue(const std::string &text, size_t count) {
    std::vector<double> value;
    for (const std::string &part : presets::Split(text)) {
        double number;
        if (text::Fits(part, "true") || text::Fits(part, "false")) value.push_back(text::Fits(part, "true"));
        else if (text::ReadNumber(part, number)) value.push_back(number);
        else return {};
    }
    if (value.size() != count) return {};
    return value;
}

std::vector<std::string> ItemsOf(const Notes &notes) {
    std::vector<std::string> items;
    std::istringstream in(TextOf(notes, "ui_items"));
    for (std::string item; std::getline(in, item, '\0');) items.push_back(item);
    return items;
}

std::optional<Setting> SettingOf(const fx::uniform &uniform) {
    const Notes &notes = uniform.annotations;
    const bool isSwitch = uniform.type.is_boolean(), isWhole = uniform.type.is_integral() && !isSwitch;
    if (Note(notes, "source") || NumberOf(notes, "hidden", 0) || NumberOf(notes, "noedit", 0)) return std::nullopt;
    if (uniform.type.is_array() || uniform.type.cols > 1 || !(isSwitch || isWhole || uniform.type.is_floating_point())) return std::nullopt;
    Setting setting;
    setting.name = uniform.name;
    setting.label = TextOf(notes, "ui_label");
    setting.help = TextOf(notes, "ui_tooltip");
    setting.category = TextOf(notes, "ui_category");
    setting.type = isSwitch ? Setting::Type::Switch : isWhole ? Setting::Type::Whole : Setting::Type::Fraction;
    setting.choices = ItemsOf(notes);
    setting.isColor = TextOf(notes, "ui_type") == "color";
    if (isSwitch) setting.most = 1;
    else if (!setting.choices.empty()) setting.most = double(setting.choices.size() - 1);
    else if (setting.isColor) setting.most = 1;
    else setting.least = NumberOf(notes, "ui_min", 0), setting.most = NumberOf(notes, "ui_max", 0);
    setting.step = isWhole || isSwitch ? 1 : NumberOf(notes, "ui_step", 0);
    for (unsigned i = 0; i < uniform.type.components(); i++) {
        const auto &first = uniform.initializer_value;
        const double number = !uniform.has_initializer_value ? 0 : isSwitch ? first.as_uint[i] != 0 : isWhole ? uniform.type.is_signed() ? first.as_int[i] : first.as_uint[i] : first.as_float[i];
        setting.usual.push_back(number);
    }
    setting.value = setting.usual;
    return setting;
}

const presets::Change *ChangeOf(const Choice &choice, const std::string &effect, const std::string &setting) {
    for (const presets::Change &change : choice.changes)
        if (change.setting == setting && text::Fits(change.effect, effect)) return &change;
    return nullptr;
}

File LoadFile(const std::string &name, const Opened &opened, const Choice &choice, Size size) {
    File file;
    file.name = name;
    file.path = opened.files.Find(name);
    if (file.path.empty()) return file.problem = Missing("it needs the file " + name, opened.files), file;
    file.program = ProgramOf(file.path, opened, DefinitionsFor(opened.preset, name), size);
    file.problem = file.program->problem;
    for (const fx::uniform &uniform : file.program->module.uniforms) {
        std::optional<Setting> setting = SettingOf(uniform);
        if (!setting) continue;
        const presets::Change *change = ChangeOf(choice, name, setting->name);
        for (const std::string &text : {opened.preset.Value(name, setting->name).value_or(""), change ? change->value : ""})
            if (const std::vector<double> value = ReadValue(text, setting->usual.size()); !value.empty()) setting->value = value;
        file.settings.push_back(*setting);
    }
    return file;
}

std::string FileOfEffect(Opened &opened, const std::string &name) {
    if (!opened.filesOfEffects) opened.filesOfEffects = opened.files.FilesOfEffects();
    const auto found = opened.filesOfEffects->find(name);
    return found == opened.filesOfEffects->end() ? "" : found->second;
}

std::vector<presets::Effect> EffectsNow(Opened &opened, const Choice &choice) {
    std::vector<presets::Effect> effects = opened.preset.Effects();
    for (presets::Effect &effect : effects) {
        if (effect.file.empty()) effect.file = FileOfEffect(opened, effect.name);
        if (const presets::Change *change = ChangeOf(choice, effect.Id(), "")) effect.on = change->value == "on";
    }
    return effects;
}

std::string Join(const std::vector<std::string> &words) {
    std::string all;
    for (const std::string &word : words) all += (all.empty() ? "" : ", ") + word;
    return all;
}

std::string Expected(const Setting &setting) {
    const std::string count = setting.usual.size() > 1 ? std::to_string(setting.usual.size()) + " numbers with commas between them" : setting.type == Setting::Type::Whole ? "a whole number" : "a number";
    if (setting.type == Setting::Type::Switch) return "on or off";
    if (!setting.choices.empty()) return "one of: " + Join(setting.choices);
    return count + (setting.HasLimits() ? " from " + looks::WriteNumber(setting.least) + " to " + looks::WriteNumber(setting.most) : "");
}

std::vector<double> ReadTyped(const Setting &setting, const std::string &text) {
    if (setting.type == Setting::Type::Switch && (text == "on" || text == "off")) return std::vector<double>(setting.usual.size(), text == "on");
    for (size_t i = 0; i < setting.choices.size(); i++)
        if (setting.usual.size() == 1 && text::Fits(text, setting.choices[i])) return {double(i)};
    const std::vector<double> value = ReadValue(text, setting.usual.size());
    const bool isRight = std::all_of(value.begin(), value.end(), [&](double number) {
        return (!setting.HasLimits() || (number >= setting.least - 1e-6 && number <= setting.most + 1e-6)) && (setting.type == Setting::Type::Fraction || number == std::floor(number));
    });
    return isRight ? value : std::vector<double>{};
}

}

const fx::annotation *Note(const Notes &notes, const char *name) {
    const auto found = std::find_if(notes.begin(), notes.end(), [&](const fx::annotation &note) { return note.name == name; });
    return found == notes.end() ? nullptr : &*found;
}
std::string TextOf(const Notes &notes, const char *name) {
    const fx::annotation *note = Note(notes, name);
    return note ? note->value.string_data : "";
}
double NumberOf(const Notes &notes, const char *name, double otherwise, int place) {
    const fx::annotation *note = Note(notes, name);
    if (!note || size_t(place) >= std::max<size_t>(1, note->type.components())) return otherwise;
    if (note->type.is_floating_point()) return note->value.as_float[place];
    return note->type.is_signed() ? note->value.as_int[place] : note->value.as_uint[place];
}

const File *Loaded::Of(const Effect &effect) const {
    const auto found = std::find_if(files.begin(), files.end(), [&](const File &file) { return file.name == effect.file; });
    return found == files.end() ? nullptr : &*found;
}

bool Load(const Choice &choice, const std::vector<std::string> &moreFolders, Size size, Loaded &loaded, std::string &error) {
    const std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Opened *opened = Open(choice, moreFolders, error);
    if (!opened) return false;
    Loaded now;
    opened->isComplete = true;
    for (const presets::Effect &one : EffectsNow(*opened, choice)) {
        Effect effect{one.name, "", one.file, "", one.on};
        const bool isThere = !one.file.empty() && !opened->files.Find(one.file).empty();
        if (!isThere) opened->isComplete = false;
        if (!one.on && !isThere) continue;
        if (one.on && one.file.empty()) effect.problem = "no effect file has it. The folders are: " + opened->files.Searched();
        else if (one.on) {
            if (!now.Of(effect)) now.files.push_back(LoadFile(one.file, *opened, choice, size));
            const File &file = *now.Of(effect);
            effect.problem = file.problem;
            if (file.problem.find("none of these folders") != std::string::npos) opened->isComplete = false;
            if (file.program && file.problem.empty()) {
                const auto &techniques = file.program->module.techniques;
                const auto technique = std::find_if(techniques.begin(), techniques.end(), [&](const fx::technique &t) { return t.name == one.name; });
                if (technique == techniques.end()) effect.problem = one.file + " has no effect with this name";
                else effect.label = TextOf(technique->annotations, "ui_label"), effect.problem = file.program->problems.at(one.name);
            }
        }
        now.effects.push_back(effect);
    }
    loaded = std::move(now);
    return true;
}

void Forget() {
    const std::lock_guard<std::recursive_mutex> lock(g_mutex);
    g_opened.Clear();
    g_programs.Clear();
}

std::vector<std::string> Problems(const Loaded &loaded) {
    std::vector<std::string> all;
    for (const Effect &effect : loaded.effects)
        if (effect.on && !effect.problem.empty()) all.push_back("the effect " + effect.name + " is left out: " + effect.problem);
    return all;
}

std::string WriteValue(const std::vector<double> &value) {
    std::string all;
    for (const double number : value) all += (all.empty() ? "" : ",") + looks::WriteNumber(number);
    return all;
}

const Effect *Find(const Loaded &loaded, const std::string &name, std::string &error) {
    std::vector<const Effect *> found;
    std::vector<std::string> names, ids;
    for (const Effect &effect : loaded.effects) {
        names.push_back(effect.name);
        if (!text::Fits(name, effect.name) && !text::Fits(name, effect.Id()) && (effect.label.empty() || !text::Fits(name, effect.label))) continue;
        found.push_back(&effect), ids.push_back(effect.Id());
    }
    if (found.size() == 1) return found[0];
    if (found.empty()) error = "the preset has no effect '" + name + "'. There are: " + Join(names);
    else error = "there are several effects with this name: " + Join(ids);
    return nullptr;
}

bool Edit(Choice &choice, const Loaded &loaded, const std::vector<std::string> &words, std::string &error) {
    error.clear();
    if (words.size() < 2) return false;
    const Effect *effect = Find(loaded, words[0], error);
    if (!effect) return false;
    if (choice.changes.size() >= presets::kMostChanges) return error = "there are too many changes. Save them as a preset first", false;
    if (words.size() == 2) {
        if (words[1] != "on" && words[1] != "off") return false;
        return presets::Put(choice.changes, {effect->Id(), "", words[1]}), true;
    }
    if (words.size() != 3) return false;
    const File *file = loaded.Of(*effect);
    if (!file) return error = "switch the effect " + effect->name + " on first", false;
    std::vector<std::string> names;
    for (const Setting &setting : file->settings) {
        names.push_back(setting.name);
        if (!text::Fits(words[1], setting.name) && (setting.label.empty() || !text::Fits(words[1], setting.label))) continue;
        auto &changes = choice.changes;
        if (words[2] == "default") {
            changes.erase(std::remove_if(changes.begin(), changes.end(), [&](const auto &one) { return one.setting == setting.name && text::Fits(one.effect, file->name); }), changes.end());
            return true;
        }
        const std::vector<double> value = ReadTyped(setting, words[2]);
        if (value.empty()) return error = setting.name + " must be " + Expected(setting), false;
        return presets::Put(changes, {file->name, setting.name, WriteValue(value)}), true;
    }
    if (names.empty()) return error = "the effect " + effect->name + " has no settings", false;
    return error = "the effect " + effect->name + " has no setting '" + words[1] + "'. There are: " + Join(names), false;
}

bool Save(const Choice &choice, const std::vector<std::string> &moreFolders, const std::string &path, Saved &saved, std::string &error) {
    const std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Opened *opened = Open(choice, moreFolders, error);
    if (!opened) return false;
    Preset preset = opened->preset;
    const std::vector<presets::Effect> effects = EffectsNow(*opened, choice);
    preset.SetEffects(effects);
    for (const presets::Change &change : choice.changes)
        if (!change.IsSwitch()) preset.Set(change.effect, change.setting, change.value);
    saved = {preset.Write(), ""};
    const std::string before = std::filesystem::path(choice.preset).parent_path().string();
    if (std::filesystem::path(path).parent_path() == before) return true;
    for (const presets::Effect &effect : effects) {
        const std::string file = opened->files.Find(effect.file);
        if (file.empty() || !opened->files.IsBesidePreset(file)) continue;
        const std::string shaders = before + "/reshade-shaders";
        if (file.rfind(shaders + "/", 0)) return saved.folder = before, true;
        saved.folder = shaders;
    }
    return true;
}

}
