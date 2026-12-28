// Values of the game's variables for a while.
#pragma once
#include "looks.h"

namespace variables {
bool Exist(const looks::Variables &wanted, std::string &error); // as numbers
looks::Variables Change(const looks::Variables &wanted);        // returns the values from before, for changing them back
} // namespace variables
