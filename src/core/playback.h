#pragma once
#include <string>

namespace playback {
void OnTick();

void Open(const std::string &file);
void Jump(int tick, bool playOn);
bool Busy();
void MuteVoices(bool on);

void Leave();
void Arrive();
}
