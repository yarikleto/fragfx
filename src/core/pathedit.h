#pragma once
#include "campath.h"
#include <string>
#include <vector>

namespace pathedit {

struct Now {
    double tick = 0;
    double rate = 128;
    campath::View view;
};

bool Knows(const std::string &verb);
std::string Run(campath::Path &path, const std::vector<std::string> &words, const Now &now, std::string &said);

}
