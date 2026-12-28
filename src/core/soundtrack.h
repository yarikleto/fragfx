#pragma once
#include <string>
#include <vector>

namespace soundtrack {

constexpr int kSampleRate = 44100, kBytesPerSample = 4, kHeaderSize = 44;

long SampleCount(const std::string &wav);

bool Align(const std::string &wav, const std::vector<long> &samplesAtFrame, int fps, const std::string &out,
           std::string &error);

}
