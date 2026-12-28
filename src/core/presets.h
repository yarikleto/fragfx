#pragma once
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace presets {

struct Change {
    std::string effect, setting, value;
    bool IsSwitch() const { return setting.empty(); }
    bool operator==(const Change &other) const { return effect == other.effect && setting == other.setting && value == other.value; }
};

struct Choice {
    std::string preset;
    std::vector<std::string> folders;
    std::vector<Change> changes;
    bool IsOff() const { return preset.empty(); }
    bool operator==(const Choice &other) const { return preset == other.preset && folders == other.folders && changes == other.changes; }
};

constexpr size_t kMostFolders = 16, kMostChanges = 400;

bool IsPath(const std::string &text);
bool ReadChange(const std::string &text, Change &change);
std::string Write(const Change &change);
void Put(std::vector<Change> &changes, const Change &change);

struct Effect {
    std::string name, file;
    bool on = false;
    std::string Id() const { return name + "@" + file; }
};

class Preset {
public:
    bool Read(const std::string &path, std::string &error);
    std::vector<Effect> Effects() const;
    std::optional<std::string> Value(const std::string &section, const std::string &key) const;
    void Set(const std::string &section, const std::string &key, const std::string &value);
    void SetEffects(const std::vector<Effect> &effects);
    std::string Write() const;

private:
    using Lines = std::vector<std::pair<std::string, std::string>>;
    Lines &Section(const std::string &name);
    std::vector<std::pair<std::string, Lines>> sections_;
};

std::vector<std::string> Split(const std::string &value);

class Files {
public:
    Files() = default;
    Files(const std::string &preset, const std::vector<std::string> &folders);
    std::string Find(const std::string &name) const;
    std::map<std::string, std::string> FilesOfEffects() const;
    bool IsBesidePreset(const std::string &path) const;
    const std::vector<std::string> &Folders() const { return visited_; }
    std::string Searched() const;
    bool operator==(const Files &other) const { return files_ == other.files_ && visited_ == other.visited_; }

private:
    void Visit(const std::string &folder, int depth);
    std::vector<std::string> named_, visited_, visitedWhole_;
    std::vector<std::pair<std::string, std::string>> files_;
    std::string besidePreset_;
};

}
