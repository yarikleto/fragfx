#pragma once
#include "killrules.h"
#include "materials.h"
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace looks {

enum class Shown { Show, Hide, Cover };
enum class Team { Any = 0, Terrorists = 2, CounterTerrorists = 3 };
struct Color {
    double red = 0, green = 0, blue = 0;
};

struct Rule {
    std::optional<materials::Part> part;
    std::string material, group, shader, model;
    std::optional<killrules::Who> player;
    Team team = Team::Any;
    Shown shown = Shown::Show;
    std::optional<Color> color, tint;
    double opacity = 1;
    std::string swap;

    bool NeedsOwner() const { return player || team != Team::Any || !model.empty(); }
    bool ChangesColors() const { return color || tint || opacity < 1 || !swap.empty(); }
};
using Rules = std::vector<Rule>;
constexpr size_t kMostRules = 32;

enum class Allowed { None, Shown, All };

bool Edit(Rules &rules, const std::vector<std::string> &words, Allowed allowed, std::string &error);
std::vector<std::pair<std::string, std::string>> Options(const Rule &rule);
std::string Write(const Rule &rule);
bool Fits(const Rule &rule, materials::Part part, const char *name, const char *group, const char *shader);

using Variables = std::vector<std::pair<std::string, double>>;
constexpr size_t kMostVariables = 16;
bool ReadVariable(const std::string &name, const std::string &value, Variables &into, std::string &error);
bool ReadVariables(const std::string &text, Variables &into, std::string &error);
std::string Write(const Variables &variables);
std::string WriteNumber(double value);

struct Look {
    Rules rules;
    bool bloom = true, blur = false, hiddenParts = false;
    double sharpFrom = 0, sharpTo = 500, blurredUntil = 0, blurredFrom = 2000, blurSize = 5;
    double smokeVeil = 1;
    Variables variables;
};
bool Same(const Look &a, const Look &b);
bool KeepsWorld(const Look &look);

}
