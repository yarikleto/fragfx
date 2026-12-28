#pragma once
#include "presets.h"
#include <memory>
#include <string>
#include <vector>

namespace effects {

struct Program;

struct Setting {
    enum class Type { Switch, Whole, Fraction };
    std::string name, label, help, category;
    Type type = Type::Fraction;
    std::vector<double> value, usual;
    double least = 0, most = 0, step = 0;
    std::vector<std::string> choices;
    bool isColor = false;
    bool HasLimits() const { return least < most; }
};

struct File {
    std::string name, path, problem;
    std::vector<Setting> settings;
    std::shared_ptr<const Program> program;
};

struct Effect {
    std::string name, label, file, problem;
    bool on = false;
    std::string Id() const { return name + "@" + file; }
    bool Works() const { return on && problem.empty(); }
};

struct Loaded {
    std::vector<Effect> effects;
    std::vector<File> files;
    const File *Of(const Effect &effect) const;
};

struct Size {
    int width = 1280, height = 720;
};

bool Load(const presets::Choice &choice, const std::vector<std::string> &moreFolders, Size size, Loaded &loaded, std::string &error);
void Forget();
std::vector<std::string> Problems(const Loaded &loaded);

const Effect *Find(const Loaded &loaded, const std::string &name, std::string &error);
bool Edit(presets::Choice &choice, const Loaded &loaded, const std::vector<std::string> &words, std::string &error);
std::string WriteValue(const std::vector<double> &value);

struct Saved {
    std::string text;
    std::string folder;
};
bool Save(const presets::Choice &choice, const std::vector<std::string> &moreFolders, const std::string &path, Saved &saved, std::string &error);

}
