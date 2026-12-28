// What the game's material system draws, and the clock of its HUD.
#pragma once
#include <cstdint>

namespace platform {

enum class Act { Show, Hide, Cover }; // Cover: only the depth is drawn, so that it still hides what is behind it

struct DrawingWatcher {
    Act (*before)();                 // something is about to be drawn
    void (*after)();                 // it was shown
    void (*target)(void *picture);   // what follows is drawn into this picture
    const uint32_t *(*clear)();      // the depth is about to be cleared; the color to fill the picture with, or nullptr
};

// Comes from the thread that draws. False if this game version does not allow it.
bool WatchDrawing(const DrawingWatcher &watcher);
void Fill(uint32_t color); // the picture that is drawn into
void HoldHudClock(bool hold);
// Changes the game's own table of OpenGL functions. False if it has no such function.
bool ReplaceOpenGl(const char *name, void *replacement, void **original);

} // namespace platform
