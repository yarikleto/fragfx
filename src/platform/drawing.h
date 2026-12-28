#pragma once
#include <cstdint>

namespace platform {

enum class Act { Show, Hide, Cover };

struct DrawingWatcher {
    Act (*before)();
    void (*after)();
    void (*target)(void *picture);
    const uint32_t *(*clear)();
};

bool WatchDrawing(const DrawingWatcher &watcher);
void Fill(uint32_t color);
void HoldHudClock(bool hold);
bool ReplaceOpenGl(const char *name, void *replacement, void **original);

}
