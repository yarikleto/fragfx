#pragma once
#include "layers.h"
#include "passes.h"
#include "sdk.h"
#include <string>
#include <vector>

namespace layering {

const layers::List &Now();
enum class From { User, Before };
bool Set(const layers::List &list, std::string &error, From from = From::User);
const std::string &Shown();
bool Show(const std::string &name, std::string &error);

bool Pick(double across, double down, std::string &error);
struct Picked {
    int id = 0;
    std::vector<passes::Hit> hits;
};
const Picked &LastPicked();
bool WaitForClick(bool on, std::string &error);
bool WaitsForClick();
bool OnEvent(const void *sdlEvent);

void OnTick();
void OnFrame(void *sdlWindow);
std::string Command(const sdk::CCommand &args);

}
