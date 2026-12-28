#pragma once
#include "effects.h"
#include "layers.h"
#include <string>
#include <vector>

namespace layereffects {

bool Allow(const layers::List &now, const layers::List &next, bool isFromUser, std::string &error);
bool LoadFor(const layers::Layer &layer, effects::Loaded &loaded, std::string &error);
bool Save(layers::Layer &layer, std::string path, bool mayReplace, std::string &error);
bool ChangeFolder(bool add, const std::string &folder, std::string &error);
bool Command(layers::List &list, const std::vector<std::string> &words, std::string &error);
void PrintProblems(const layers::Layer &layer);

}
