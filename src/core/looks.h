// How a layer changes what the game draws: rules, settings of the picture and variables. fragfx-core checks job files
// with them too, so nothing here may need the game.
#pragma once
#include "killrules.h"
#include "materials.h"
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace looks {

enum class Shown { Show, Hide, Cover }; // Cover: not seen, but still in front of what is behind
enum class Team { Any = 0, Terrorists = 2, CounterTerrorists = 3 }; // the numbers of the game
struct Color {
    double red = 0, green = 0, blue = 0; // 0 to 1
};

struct Rule {
    // What it is for: all of it has to fit. A rule without any of it fits everything.
    std::optional<materials::Part> part;
    std::string material, group, shader, model; // empty: any
    std::optional<killrules::Who> player;
    Team team = Team::Any;
    // How that is drawn.
    Shown shown = Shown::Show;
    std::optional<Color> color, tint;
    double opacity = 1;
    std::string swap; // the name of another material

    bool NeedsOwner() const { return player || team != Team::Any || !model.empty(); }
    bool ChangesColors() const { return color || tint || opacity < 1 || !swap.empty(); }
};
using Rules = std::vector<Rule>;
constexpr size_t kMostRules = 32;

enum class Allowed { None, Shown, All }; // what rules of a layer may do

// add <option>=<value> ..., edit <number> <option>=<value>|-<option> ..., move <number> <number>, remove <number>, clear.
// Leaves the rules alone if it fails.
bool Edit(Rules &rules, const std::vector<std::string> &words, Allowed allowed, std::string &error);
std::vector<std::pair<std::string, std::string>> Options(const Rule &rule); // that it has
std::string Write(const Rule &rule); // as after add
// The part of a rule that is about the material.
bool Fits(const Rule &rule, materials::Part part, const char *name, const char *group, const char *shader);

using Variables = std::vector<std::pair<std::string, double>>; // of the game
constexpr size_t kMostVariables = 16;
bool ReadVariable(const std::string &name, const std::string &value, Variables &into, std::string &error);
bool ReadVariables(const std::string &text, Variables &into, std::string &error); // <name>=<value>,... or none
std::string Write(const Variables &variables);
std::string WriteNumber(double value);

struct Look {
    Rules rules;
    bool bloom = true, blur = false, hiddenParts = false;
    double sharpFrom = 0, sharpTo = 500, blurredUntil = 0, blurredFrom = 2000, blurSize = 5;
    double smokeVeil = 1; // 0 to 1
    Variables variables;
};
bool Same(const Look &a, const Look &b); // the pictures are the same
bool KeepsWorld(const Look &look);       // without players, it is the usual picture

} // namespace looks
