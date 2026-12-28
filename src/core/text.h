#pragma once
#include <string>
#include <vector>

namespace text {
std::vector<std::string> Words(const std::string &line);
std::string After(const std::string &line, int words);
bool Fits(const std::string &pattern, const std::string &text);
bool IsSoundName(const std::string &text);
std::string Readable(const std::string &text);
bool ReadNumber(const std::string &text, double &value);
}
