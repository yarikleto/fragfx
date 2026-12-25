// Lines the WAV written by the game up with the recorded frames. No game or platform dependencies.
#pragma once
#include <string>
#include <vector>

namespace soundtrack {

constexpr int kSampleRate = 44100, kBytesPerSample = 4, kHeaderSize = 44; // startmovie: 16-bit stereo PCM

// Samples in the WAV so far, from its size; the header is only complete after endmovie. -1 if unreadable.
long SampleCount(const std::string &wav);

// samplesAtFrame[k] is SampleCount() when frame k was presented. Writes a WAV exactly as long as the
// video: sound before the first frame is dropped, and pauses (when the game writes nothing) are silent.
bool Align(const std::string &wav, const std::vector<long> &samplesAtFrame, int fps, const std::string &out,
           std::string &error);

} // namespace soundtrack
