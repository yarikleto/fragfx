#include "presets.h"
#include "text.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace presets {
namespace {

namespace fs = std::filesystem;

constexpr size_t kLongestPath = 1000, kLargestPreset = 4 << 20, kMostFiles = 20000;
constexpr int kDeepest = 6;

std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(tolower(c)); });
    return text;
}

std::string Trim(const std::string &text) {
    const size_t first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string NameOf(const std::string &path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string FolderOf(const std::string &path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? "." : slash ? path.substr(0, slash) : "/";
}

Effect ReadEffect(const std::string &text) {
    const size_t at = text.find('@');
    return at == std::string::npos ? Effect{text, ""} : Effect{text.substr(0, at), text.substr(at + 1)};
}

bool IsSame(const Effect &a, const Effect &b) { return a.name == b.name && (a.file.empty() || b.file.empty() || text::Fits(a.file, b.file)); }

bool IsPartOfName(char c) { return isalnum((unsigned char)c) || c == '_'; }

std::string ReadFile(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}

}

bool IsPath(const std::string &text) {
    return !text.empty() && text.size() <= kLongestPath && std::none_of(text.begin(), text.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f || strchr("\"|", c); });
}

bool ReadChange(const std::string &text, Change &change) {
    if (!IsPath(text)) return false;
    const size_t value = text.rfind(' ');
    if (value == std::string::npos || value + 1 == text.size() || !value) return false;
    change = {text.substr(0, value), "", text.substr(value + 1)};
    const bool isOnOrOff = change.value == "on" || change.value == "off", isEffect = change.effect.find('@') != std::string::npos;
    if (isOnOrOff && isEffect) return true;
    const size_t setting = change.effect.rfind(' ');
    if (isOnOrOff) change.value = change.value == "on" ? "1" : "0";
    if (setting == std::string::npos || setting + 1 == change.effect.size() || !setting) return false;
    change.setting = change.effect.substr(setting + 1);
    change.effect.resize(setting);
    return true;
}

std::string Write(const Change &change) { return change.effect + " " + (change.IsSwitch() ? "" : change.setting + " ") + change.value; }

void Put(std::vector<Change> &changes, const Change &change) {
    const auto old = std::find_if(changes.begin(), changes.end(), [&](const Change &one) { return one.effect == change.effect && one.setting == change.setting; });
    if (old == changes.end()) changes.push_back(change);
    else old->value = change.value;
}

std::vector<std::string> Split(const std::string &value) {
    std::vector<std::string> parts(1);
    for (size_t i = 0; i < value.size(); i++) {
        if (value[i] != ',') parts.back() += value[i];
        else if (i + 1 < value.size() && value[i + 1] == ',') parts.back() += value[i++];
        else parts.emplace_back();
    }
    for (std::string &part : parts) part = Trim(part);
    parts.erase(std::remove(parts.begin(), parts.end(), ""), parts.end());
    return parts;
}

Preset::Lines &Preset::Section(const std::string &name) {
    for (auto &[existing, lines] : sections_)
        if (Lower(existing) == Lower(name)) return lines;
    return sections_.emplace_back(name, Lines{}).second;
}

bool Preset::Read(const std::string &path, std::string &error) {
    std::error_code problem;
    const auto size = fs::is_regular_file(path, problem) ? fs::file_size(path, problem) : 0;
    if (!fs::exists(path, problem)) return error = "there is no preset " + path, false;
    std::istringstream in(size && size <= kLargestPreset ? ReadFile(path) : "");
    sections_.clear();
    std::string section;
    bool first = true;
    for (std::string line; std::getline(in, line);) {
        if (std::exchange(first, false) && line.rfind("\xef\xbb\xbf", 0) == 0) line.erase(0, 3);
        line = Trim(line);
        if (line.empty() || strchr(";/#", line[0])) continue;
        const size_t equals = line.find('=');
        if (line[0] == '[') section = Trim(line.substr(1, line.find(']') - 1));
        else if (equals != std::string::npos) Section(section).push_back({Trim(line.substr(0, equals)), Trim(line.substr(equals + 1))});
    }
    if (Value("", "Techniques")) return true;
    return error = path + " is not a preset of ReShade: it has no list of effects", false;
}

std::optional<std::string> Preset::Value(const std::string &section, const std::string &key) const {
    for (const auto &[name, lines] : sections_)
        if (Lower(name) == Lower(section))
            for (const auto &[known, value] : lines)
                if (known == key) return value;
    return std::nullopt;
}

void Preset::Set(const std::string &section, const std::string &key, const std::string &value) {
    if (section.empty() && (sections_.empty() || !sections_[0].first.empty())) sections_.insert(sections_.begin(), {"", {}});
    Lines &lines = Section(section);
    const auto old = std::find_if(lines.begin(), lines.end(), [&](const auto &line) { return line.first == key; });
    if (old == lines.end()) lines.push_back({key, value});
    else old->second = value;
}

std::vector<Effect> Preset::Effects() const {
    std::vector<Effect> on, all;
    for (const std::string &one : Split(Value("", "Techniques").value_or(""))) on.push_back(ReadEffect(one));
    for (const std::string &one : Split(Value("", "TechniqueSorting").value_or(""))) all.push_back(ReadEffect(one));
    for (Effect &effect : on) {
        effect.on = true;
        const auto sorted = std::find_if(all.begin(), all.end(), [&](const Effect &one) { return IsSame(one, effect); });
        if (sorted == all.end()) all.push_back(effect);
        else sorted->on = true;
    }
    return all;
}

void Preset::SetEffects(const std::vector<Effect> &effects) {
    std::string on, all;
    for (const Effect &effect : effects) {
        const std::string id = effect.file.empty() ? effect.name : effect.Id();
        if (effect.on) on += (on.empty() ? "" : ",") + id;
        all += (all.empty() ? "" : ",") + id;
    }
    Set("", "Techniques", on);
    Set("", "TechniqueSorting", all);
}

std::string Preset::Write() const {
    std::string all;
    for (const auto &[name, lines] : sections_) {
        if (!name.empty()) all += (all.empty() ? "[" : "\n[") + name + "]\n";
        for (const auto &[key, value] : lines) all += key + "=" + value + "\n";
    }
    return all;
}

Files::Files(const std::string &preset, const std::vector<std::string> &folders) {
    std::error_code problem;
    besidePreset_ = FolderOf(preset);
    named_.push_back(besidePreset_);
    for (fs::directory_iterator at(besidePreset_, fs::directory_options::skip_permission_denied, problem), end; !problem && at != end; at.increment(problem))
        if (files_.size() < kMostFiles && !at->is_directory(problem)) files_.push_back({Lower(at->path().filename().string()), at->path().string()});
    visited_.push_back(besidePreset_);
    Visit(besidePreset_ + "/reshade-shaders", 0);
    for (const std::string &folder : folders) {
        if (folder != besidePreset_) named_.push_back(folder);
        Visit(folder, 0);
        if (Lower(NameOf(folder)) == "shaders") Visit(FolderOf(folder) + "/Textures", 0);
    }
}

void Files::Visit(const std::string &folder, int depth) {
    std::error_code problem;
    std::vector<std::string> inside;
    const bool wasVisited = std::find(visitedWhole_.begin(), visitedWhole_.end(), folder) != visitedWhole_.end();
    if (wasVisited || !fs::is_directory(folder, problem)) return;
    visitedWhole_.push_back(folder);
    if (folder != besidePreset_) visited_.push_back(folder);
    for (fs::directory_iterator at(folder, fs::directory_options::skip_permission_denied, problem), end; !problem && at != end; at.increment(problem)) {
        const std::string name = at->path().filename().string();
        if (files_.size() >= kMostFiles || name[0] == '.') continue;
        if (at->is_directory(problem)) inside.push_back(at->path().string());
        else files_.push_back({Lower(name), at->path().string()});
    }
    std::sort(inside.begin(), inside.end());
    if (depth < kDeepest)
        for (const std::string &one : inside) Visit(one, depth + 1);
}

std::string Files::Find(const std::string &name) const {
    const std::string wanted = Lower(NameOf(name));
    const auto found = std::find_if(files_.begin(), files_.end(), [&](const auto &file) { return file.first == wanted; });
    return found == files_.end() ? "" : found->second;
}

std::map<std::string, std::string> Files::FilesOfEffects() const {
    static const std::string kWord = "technique", kSpace = " \t\r\n";
    std::map<std::string, std::string> all;
    for (const auto &[lower, path] : files_) {
        if (lower.size() <= 3 || lower.substr(lower.size() - 3) != ".fx") continue;
        const std::string text = ReadFile(path);
        for (size_t at = text.find(kWord); at != std::string::npos; at = text.find(kWord, at + 1)) {
            size_t end = at + kWord.size();
            if (at && IsPartOfName(text[at - 1])) continue;
            if (!text.compare(end, 2, "10") || !text.compare(end, 2, "11")) end += 2;
            const size_t name = text.find_first_not_of(kSpace, end);
            if (name == end || name == std::string::npos) continue;
            const auto after = std::find_if_not(text.begin() + long(name), text.end(), IsPartOfName);
            if (after != text.begin() + long(name)) all.emplace(std::string(text.begin() + long(name), after), NameOf(path));
        }
    }
    return all;
}

bool Files::IsBesidePreset(const std::string &path) const {
    return FolderOf(path) == besidePreset_ || path.rfind(besidePreset_ + "/reshade-shaders/", 0) == 0;
}

std::string Files::Searched() const {
    std::string all;
    for (const std::string &folder : named_) all += (all.empty() ? "" : ", ") + folder;
    return all;
}

}
