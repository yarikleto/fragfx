#pragma once
#include "effectcanvas.h"
#include "looks.h"
#include "opengl.h"
#include "presets.h"
#include <string>
#include <vector>

namespace effectdrawing {

struct Use {
    presets::Choice choice;
    looks::Look look;
    int pass = 0;
};

bool IsAvailable();
void UseClock(effects::Moment (*now)());
void UseFolders(const std::vector<std::string> &folders);
const std::vector<std::string> &Folders();
void NextPicture(const std::vector<Use> &uses);
effects::Size LastSize();
GLuint Draw(size_t use, GLuint picture, int width, int height);
std::string ProblemOf(const presets::Choice &choice, const std::string &effect);
std::vector<std::string> Problems(const presets::Choice &choice, const effects::Loaded &loaded);
void Rest();

}
