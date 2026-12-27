// Reading what users type after a command.
#pragma once
#include <string>
#include <vector>

namespace text {
// Splits at spaces. A quote can begin anywhere in a word: name="a b" is one word.
std::vector<std::string> Words(const std::string &line);
// What follows the first words, as it was typed.
std::string After(const std::string &line, int words);
// The whole text fits; * stands for any part of it. Upper and lower case are the same, and so are \ and /.
bool Fits(const std::string &pattern, const std::string &text);
bool IsSoundName(const std::string &text); // or a part of one, with * for any text
bool ReadNumber(const std::string &text, double &value);
} // namespace text
