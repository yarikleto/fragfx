// Selects and changes the points of a camera path, as the words after afx_path say. Needs nothing of the game.
#pragma once
#include "campath.h"
#include <string>
#include <vector>

namespace pathedit {

struct Now {
    double tick = 0;
    double rate = 128; // ticks in a second
    campath::View view;
};

bool Knows(const std::string &verb);
// Changes the selected points, or all if none is selected. Returns the problem and then leaves the path alone.
// `said` is what the user should know about the result.
std::string Run(campath::Path &path, const std::vector<std::string> &words, const Now &now, std::string &said);

} // namespace pathedit
