#pragma once

namespace background {
enum Reason { kRecording = 1, kStudio = 2 };
bool Keep(Reason reason, bool on);
void OnTick();
}
