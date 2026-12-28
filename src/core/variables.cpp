#include "variables.h"
#include "engine.h"

namespace variables {

bool Exist(const looks::Variables &wanted, std::string &error) {
    double value;
    for (const auto &[name, ignored] : wanted)
        if (!engine::GetCvarNumber(name.c_str(), value)) return error = "the game has no variable " + name + " that is a number", false;
    return true;
}

looks::Variables Change(const looks::Variables &wanted) {
    looks::Variables before;
    for (const auto &[name, value] : wanted) {
        double usual;
        if (engine::GetCvarNumber(name.c_str(), usual) && engine::OverrideCvar(name.c_str(), value)) before.push_back({name, usual});
    }
    return before;
}

} // namespace variables
