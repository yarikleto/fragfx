#pragma once
#include <string>

namespace playback {
void OnTick();

void Open(const std::string &file);
void Jump(int tick, bool playOn);
bool Busy();

// For the job player, which watches its jumps itself.
void Leave();
void Arrive();
} // namespace playback
