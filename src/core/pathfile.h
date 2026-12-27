// Files with camera paths and stored views, in our JSON and in the XML of HLAE. fragfx-core uses the same code, so
// nothing here may need the game.
#pragma once
#include "campath.h"
#include <map>
#include <string>

namespace pathfile {

// HLAE counts in seconds of the match, a demo in ticks.
struct Clock {
    double zero = 0;   // seconds of the match at tick 0
    double rate = 128; // ticks in a second
};

bool IsXml(const std::string &text);

// Numbers are written so that reading them gives exactly the same values.
std::string ToJson(const campath::Path &path);
bool FromJson(const std::string &text, campath::Path &path, std::string &error, size_t least = campath::kMinPoints);
std::string ToXml(const campath::Path &path, const Clock &clock);
bool FromXml(const std::string &text, const Clock &clock, campath::Path &path, std::string &error);

using Views = std::map<std::string, campath::View>;
bool IsViewName(const std::string &name);
std::string ToJson(const Views &views);
bool FromJson(const std::string &text, Views &views, std::string &error);
std::string ToXml(const Views &views);
bool FromXml(const std::string &text, Views &views, std::string &error);

} // namespace pathfile
