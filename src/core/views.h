// Views that the user has stored under names. Needs nothing of the game.
#pragma once
#include "pathfile.h"
#include <string>
#include <vector>

namespace views {

struct Result {
    std::string problem, said;
    bool changed = false; // the stored views
    bool moved = false;   // `view` is where the camera shall go
    campath::View view;
};
// `words` are those after afx_cam views. `shown` is the view on the screen, `aim` the one that the hand steers.
Result Run(pathfile::Views &views, const std::vector<std::string> &words, const campath::View &shown, const campath::View &aim);

} // namespace views
