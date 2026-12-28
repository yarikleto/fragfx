#pragma once
#include "pathfile.h"
#include <string>
#include <vector>

namespace views {

struct Result {
    std::string problem, said;
    bool changed = false;
    bool moved = false;
    campath::View view;
};
Result Run(pathfile::Views &views, const std::vector<std::string> &words, const campath::View &shown, const campath::View &aim);

}
