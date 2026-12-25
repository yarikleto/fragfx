#pragma once
#include <atomic>
#include <cstdint>

namespace stats {
inline std::atomic<uint64_t> frames{0};
inline std::atomic<uint64_t> ticks{0};
} // namespace stats
