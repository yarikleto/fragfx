#pragma once

namespace background {
enum Reason { kRecording = 1, kStudio = 2 };
// Full speed and sound while another window is in front. False if the sound cannot be kept.
bool Keep(Reason reason, bool on);
void OnTick();
} // namespace background
