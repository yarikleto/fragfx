#include "text.h"
#include <cstring>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <locale>
#include <sstream>

namespace text {

std::vector<std::string> Words(const std::string &line) {
    std::vector<std::string> words;
    bool inWord = false, quoted = false;
    for (char c : line) {
        if (!quoted && strchr(" \t\r\n", c)) {
            inWord = false;
            continue;
        }
        if (!inWord) words.emplace_back();
        inWord = true;
        if (c == '"') quoted = !quoted;
        else words.back() += c;
    }
    return words;
}

std::string After(const std::string &line, int words) {
    size_t at = line.find_first_not_of(" \t");
    while (words-- > 0 && at != std::string::npos) at = line.find_first_not_of(" \t", line.find_first_of(" \t", at));
    return at == std::string::npos ? "" : line.substr(at);
}

bool Fits(const std::string &pattern, const std::string &text) {
    auto plain = [](char c) { return c == '\\' ? '/' : char(tolower(static_cast<unsigned char>(c))); };
    size_t p = 0, t = 0, star = std::string::npos, from = 0;
    while (t < text.size()) {
        if (p < pattern.size() && pattern[p] == '*') star = p++, from = t;
        else if (p < pattern.size() && plain(pattern[p]) == plain(text[t])) p++, t++;
        else if (star != std::string::npos) p = star + 1, t = ++from;
        else return false;
    }
    while (p < pattern.size() && pattern[p] == '*') p++;
    return p == pattern.size();
}

bool IsSoundName(const std::string &text) {
    constexpr size_t kLongest = 200;
    return text.size() <= kLongest && text.find_first_not_of("* ") != std::string::npos &&
           std::none_of(text.begin(), text.end(), [](unsigned char c) { return c < 0x20 || c == '"'; });
}

bool ReadNumber(const std::string &text, double &value) {
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    return (in >> value) && in.eof() && std::isfinite(value);
}

} // namespace text
