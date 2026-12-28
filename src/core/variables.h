#pragma once
#include "looks.h"

namespace variables {
bool Exist(const looks::Variables &wanted, std::string &error);
looks::Variables Change(const looks::Variables &wanted);
}
