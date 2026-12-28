#include "exposure.h"
#include "../platform/class_table.h"
#include <cstdint>
#include <cstring>

namespace {

constexpr int kNumbers = 0x6d0; // where they begin in the game's object
unsigned char *g_object = nullptr;

const unsigned char *Target(const unsigned char *offset) {
    int32_t distance;
    memcpy(&distance, offset, sizeof distance);
    return offset + sizeof distance + distance;
}

} // namespace

namespace exposure {

// It calls a short function that gets the object and hands it on:
// push rbp; mov rbp, rsp; call ...; lea rdi, [rip + object]; pop rbp; jmp ...
bool Find(void *renderView) {
    constexpr int kFurthest = 0x800;
    constexpr unsigned char kBegin[] = {0x55, 0x48, 0x89, 0xe5, 0xe8}, kGet[] = {0x48, 0x8d, 0x3d}, kEnd[] = {0x5d, 0xe9}, kCall = 0xe8;
    auto *code = static_cast<const unsigned char *>(renderView);
    for (int i = 0; i < kFurthest && !g_object; i++) {
        if (code[i] != kCall) continue;
        const unsigned char *f = Target(code + i + 1);
        if (f < code - 0x10000000 || f > code + 0x10000000 || !platform::InSameFile(code, f)) continue;
        if (!memcmp(f, kBegin, sizeof kBegin) && !memcmp(f + 9, kGet, sizeof kGet) && !memcmp(f + 16, kEnd, sizeof kEnd))
            g_object = const_cast<unsigned char *>(Target(f + 12));
    }
    return g_object;
}

State Get() {
    State state;
    memcpy(state.data(), g_object + kNumbers, state.size());
    return state;
}
void Set(const State &state) { memcpy(g_object + kNumbers, state.data(), state.size()); }

} // namespace exposure
