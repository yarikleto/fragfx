#pragma once
#include "sdk.h"
#include <string>

namespace hud {
bool Set(const std::string &choice, std::string &error);
const std::string &Choice();
std::string Command(const sdk::CCommand &args);
}
