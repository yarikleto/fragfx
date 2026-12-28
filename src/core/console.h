#pragma once
#include "sdk.h"
#include <string>

namespace console {
bool Init();
void Print(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

bool Run(const std::string &line, std::string &problem);
}
