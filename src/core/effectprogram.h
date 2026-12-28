#pragma once
#include "effect_module.hpp"
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace effects {

struct Shader {
    std::string text;
    std::vector<std::pair<std::string, int>> samplers;
};

struct Program {
    reshadefx::effect::effect_module module;
    std::map<std::string, Shader> shaders;
    std::map<std::string, std::string> problems;
    std::map<std::string, std::string> pictures;
    std::map<std::string, std::string> includes;
    std::string problem;
};

Shader ToOpenGl41(const std::string &text, bool isVertex);

const reshadefx::effect::annotation *Note(const std::vector<reshadefx::effect::annotation> &notes, const char *name);
std::string TextOf(const std::vector<reshadefx::effect::annotation> &notes, const char *name);
double NumberOf(const std::vector<reshadefx::effect::annotation> &notes, const char *name, double otherwise, int place = 0);

}
