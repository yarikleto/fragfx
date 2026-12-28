#include "layereffects.h"
#include "console.h"
#include "effectdrawing.h"
#include "recorder.h"
#include "text.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace layereffects {
namespace {

std::string Sentence(const std::string &text) { return text.empty() ? text : text + "."; }

std::string Limits(const effects::Setting &setting) {
    if (setting.type == effects::Setting::Type::Switch) return " (on or off)";
    if (!setting.choices.empty()) {
        std::string all;
        for (const std::string &choice : setting.choices) all += (all.empty() ? "" : ", ") + choice;
        return " (" + all + ")";
    }
    return setting.HasLimits() ? " (" + looks::WriteNumber(setting.least) + " to " + looks::WriteNumber(setting.most) + ")" : "";
}

std::string ValueOf(const effects::Setting &setting) {
    if (setting.type == effects::Setting::Type::Switch && setting.value.size() == 1) return setting.value[0] ? "on" : "off";
    const size_t choice = size_t(setting.value.empty() ? 0 : std::max(0.0, setting.value[0]));
    return setting.value.size() == 1 && choice < setting.choices.size() ? setting.choices[choice] : effects::WriteValue(setting.value);
}

bool IsChanged(const presets::Choice &choice, const std::string &effect, const std::string &setting) {
    return std::any_of(choice.changes.begin(), choice.changes.end(), [&](const presets::Change &change) { return change.effect == effect && change.setting == setting; });
}

void PrintEffects(const layers::Layer &layer, const effects::Loaded &loaded) {
    auto star = [&](const std::string &effect, const std::string &setting) { return IsChanged(layer.effects, effect, setting) ? " *" : ""; };
    console::Print("Preset: %s\n", layer.effects.preset.c_str());
    for (const effects::Effect &effect : loaded.effects) {
        console::Print("%s, %s%s%s\n", effect.Id().c_str(), effect.on ? "on" : "off", star(effect.Id(), ""), effect.label.empty() ? "" : (": " + effect.label).c_str());
        const effects::File *file = effect.Works() ? loaded.Of(effect) : nullptr;
        if (!file) continue;
        for (const effects::Setting &setting : file->settings)
            console::Print("    %s %s%s%s\n", setting.name.c_str(), ValueOf(setting).c_str(), star(file->name, setting.name), Limits(setting).c_str());
    }
    if (loaded.effects.empty()) console::Print("The preset has no effects.\n");
    if (!layer.effects.changes.empty()) console::Print("* changed here, not in the preset. Save it with afx_layer effect %s save <file>\n", layer.name.c_str());
    for (const std::string &folder : effectdrawing::Folders()) console::Print("Folder with effects: %s\n", folder.c_str());
    PrintProblems(layer);
}

bool WriteFile(const std::string &path, const std::string &text) {
    const std::string part = path + ".part-" + std::to_string(getpid());
    {
        std::ofstream out(part, std::ios::binary);
        out << text;
        if (out.flush()) return !rename(part.c_str(), path.c_str());
    }
    unlink(part.c_str());
    return false;
}

layers::Layer *LayerFor(layers::List &list, const std::string &name, std::string &error) {
    const layers::Layer *layer = layers::Find(list, name);
    if (!layer) return layers::Edit(list, {"remove", name}, error), nullptr;
    if (!layers::HasEffects(layer->kind)) return error = std::string("a ") + layers::KindName(layer->kind) + " layer has no effects. Layers of the kinds clean and world have them", nullptr;
    if (layer->effects.IsOff()) return error = "the layer " + layer->name + " has no preset. Choose one with afx_layer set " + layer->name + " effects <preset>", nullptr;
    return const_cast<layers::Layer *>(layer);
}

}

bool Allow(const layers::List &now, const layers::List &next, bool isFromUser, std::string &error) {
    auto isKnown = [&](const std::string &preset) { return std::any_of(now.begin(), now.end(), [&](const layers::Layer &layer) { return layer.effects.preset == preset; }); };
    for (const layers::Layer &layer : next) {
        if (layer.effects.IsOff()) continue;
        if (!effectdrawing::IsAvailable()) return error = "effects are not available on this computer: it has no OpenGL 4.1", false;
        presets::Preset preset;
        if (isFromUser && !isKnown(layer.effects.preset) && !preset.Read(layer.effects.preset, error)) return false;
    }
    return true;
}

bool LoadFor(const layers::Layer &layer, effects::Loaded &loaded, std::string &error) {
    return effects::Load(layer.effects, effectdrawing::Folders(), effectdrawing::LastSize(), loaded, error);
}

void PrintProblems(const layers::Layer &layer) {
    effects::Loaded loaded;
    std::string error;
    if (layer.effects.IsOff()) return;
    if (!LoadFor(layer, loaded, error)) return console::Print("afx_layer: %s\n", Sentence(error).c_str());
    for (const std::string &problem : effectdrawing::Problems(layer.effects, loaded)) console::Print("afx_layer: %s\n", Sentence(problem).c_str());
}

bool ChangeFolder(bool add, const std::string &name, std::string &error) {
    std::vector<std::string> folders = effectdrawing::Folders();
    std::error_code ignored;
    const std::string folder = name.size() > 1 && name.back() == '/' ? name.substr(0, name.size() - 1) : name;
    const auto known = std::find(folders.begin(), folders.end(), folder);
    if (!add && known == folders.end()) return error = "the folder " + folder + " is not in the list", false;
    if (!add) folders.erase(known);
    else if (!presets::IsPath(folder) || !std::filesystem::is_directory(folder, ignored)) return error = "there is no folder " + folder, false;
    else if (known != folders.end()) return true;
    else if (folders.size() >= presets::kMostFolders) return error = "there can be at most " + std::to_string(presets::kMostFolders) + " folders", false;
    else folders.push_back(folder);
    effectdrawing::UseFolders(folders);
    return true;
}

bool Save(layers::Layer &layer, std::string path, bool mayReplace, std::string &error) {
    std::error_code ignored;
    if (path.size() < 4 || !text::Fits(path.substr(path.size() - 4), ".ini")) path += ".ini";
    if (!presets::IsPath(path)) return error = "the preset cannot have this name", false;
    if (!mayReplace && std::filesystem::exists(path, ignored)) return error = "there is already a file " + path + ". Give the preset another name", false;
    effects::Saved saved;
    if (!effects::Save(layer.effects, effectdrawing::Folders(), path, saved, error)) return false;
    if (!WriteFile(path, saved.text)) return error = "cannot write " + path, false;
    layer.effects.preset = path;
    layer.effects.changes.clear();
    console::Print("afx_layer: saved %s. The layer %s uses it now.\n", path.c_str(), layer.name.c_str());
    if (saved.folder.empty()) return true;
    console::Print("afx_layer: its effects stay in %s. FragFX looks for effects there too now.\n", saved.folder.c_str());
    return ChangeFolder(true, saved.folder, error);
}

bool Command(layers::List &list, const std::vector<std::string> &words, std::string &error) {
    if (words.size() == 4 && words[1] == "folder" && (words[2] == "add" || words[2] == "remove")) {
        if (ChangeFolder(words[2] == "add", recorder::ResolvePath(words[3]), error) && words[2] == "add")
            for (const layers::Layer &layer : list) PrintProblems(layer);
        return error.empty();
    }
    if (words.size() < 3 || words[1] == "folder") return false;
    layers::Layer *layer = LayerFor(list, words[1], error);
    if (!layer) return false;
    if (words.size() == 4 && words[2] == "save") return Save(*layer, recorder::ResolvePath(words[3]), false, error);
    effects::Loaded loaded;
    if (!LoadFor(*layer, loaded, error)) return false;
    if (words.size() == 3 && words[2] == "list") return PrintEffects(*layer, loaded), true;
    if (!effects::Edit(layer->effects, loaded, {words.begin() + 2, words.end()}, error)) return false;
    if (words.size() == 4 && words[3] == "on") PrintProblems(*layer);
    return true;
}

}
