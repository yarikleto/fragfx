#include "../drawing.h"
#include "rebind.h"
#include <algorithm>
#include <cstring>
#include <dlfcn.h>
#include <mach-o/dyld.h>

namespace {

#define DEVICE "_ZN16IDirect3DDevice9"
constexpr const char *kDrawIndexed = DEVICE "20DrawIndexedPrimitiveE17_D3DPRIMITIVETYPEijjjj",
                     *kDraw = DEVICE "13DrawPrimitiveE17_D3DPRIMITIVETYPEjj",
                     *kSetTarget = DEVICE "15SetRenderTargetEjP17IDirect3DSurface9",
                     *kClear = DEVICE "5ClearEjPK8_D3DRECTjjfj",
                     *kSetState = DEVICE "14SetRenderStateE19_D3DRENDERSTATETYPEj";
constexpr int kColorWrite = 168;
constexpr unsigned kClearColor = 1;

int (*g_drawIndexed)(void *, int, int, unsigned, unsigned, unsigned, unsigned) = nullptr;
int (*g_draw)(void *, int, unsigned, unsigned) = nullptr;
int (*g_setTarget)(void *, unsigned, void *) = nullptr;
int (*g_clear)(void *, unsigned, const void *, unsigned, unsigned, float, unsigned) = nullptr;
int (*g_setState)(void *, int, unsigned) = nullptr;

platform::DrawingWatcher g_watcher;
void *g_device = nullptr;
unsigned g_colorWrite = 15;

double (*g_seconds)() = nullptr;
uint64_t (*g_microseconds)() = nullptr;
double g_heldSeconds = 0;
uint64_t g_heldMicroseconds = 0;
bool g_held = false;

template <typename F> int Decide(void *device, F draw) {
    g_device = device;
    const platform::Act act = g_watcher.before();
    if (act == platform::Act::Hide) return 0;
    if (act == platform::Act::Show) {
        const int result = draw();
        g_watcher.after();
        return result;
    }
    const unsigned usual = g_colorWrite;
    g_setState(device, kColorWrite, 0);
    const int result = draw();
    g_setState(device, kColorWrite, usual);
    return result;
}

int OnDrawIndexed(void *device, int type, int base, unsigned least, unsigned vertices, unsigned start, unsigned count) {
    return Decide(device, [&] { return g_drawIndexed(device, type, base, least, vertices, start, count); });
}
int OnDraw(void *device, int type, unsigned start, unsigned count) {
    return Decide(device, [&] { return g_draw(device, type, start, count); });
}
int OnSetTarget(void *device, unsigned index, void *picture) {
    if (!index) g_watcher.target(picture);
    return g_setTarget(device, index, picture);
}
int OnClear(void *device, unsigned areas, const void *area, unsigned what, unsigned color, float depth, unsigned stencil) {
    g_device = device;
    const uint32_t *wanted = g_watcher.clear();
    return wanted ? g_clear(device, areas, area, what | kClearColor, *wanted, depth, stencil) : g_clear(device, areas, area, what, color, depth, stencil);
}
int OnSetState(void *device, int state, unsigned value) {
    if (state == kColorWrite) g_colorWrite = value;
    return g_setState(device, state, value);
}

double Seconds() { return g_held ? g_heldSeconds : g_seconds(); }
uint64_t Microseconds() { return g_held ? g_heldMicroseconds : g_microseconds(); }

template <typename F> bool ReplaceIn(const char *file, const char *symbol, F replacement, F &original) {
    int found = 0;
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const char *name = strrchr(_dyld_get_image_name(i), '/');
        if (name && !strncmp(name + 1, file, strlen(file)))
            found += RebindImport(reinterpret_cast<const mach_header_64 *>(_dyld_get_image_header(i)), _dyld_get_image_vmaddr_slide(i), symbol,
                                  reinterpret_cast<void *>(replacement), reinterpret_cast<void **>(&original));
    }
    return found > 0;
}

} // namespace

namespace platform {

bool WatchDrawing(const DrawingWatcher &watcher) {
    constexpr const char *kMaterials = "materialsystem.dylib", *kHud = "panorama";
    g_watcher = watcher;
    return ReplaceIn(kMaterials, kSetState, OnSetState, g_setState) && ReplaceIn(kMaterials, kDrawIndexed, OnDrawIndexed, g_drawIndexed) &&
           ReplaceIn(kMaterials, kDraw, OnDraw, g_draw) && ReplaceIn(kMaterials, kSetTarget, OnSetTarget, g_setTarget) &&
           ReplaceIn(kMaterials, kClear, OnClear, g_clear) && ReplaceIn(kHud, "Plat_FloatTime", Seconds, g_seconds) &&
           ReplaceIn(kHud, "Plat_USTime", Microseconds, g_microseconds);
}

void Fill(uint32_t color) {
    if (g_device) g_clear(g_device, 0, nullptr, kClearColor, color, 1, 0);
}

void HoldHudClock(bool hold) {
    g_held = false;
    if (hold) g_heldSeconds = Seconds(), g_heldMicroseconds = Microseconds();
    g_held = hold;
}

bool ReplaceOpenGl(const char *name, void *replacement, void **original) {
    constexpr size_t kFunctions = 0x608 / sizeof(void *);
    static void *const library = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_NOW), *const game = dlopen("libtogl.dylib", RTLD_NOLOAD | RTLD_NOW);
    static const auto getTable = game ? reinterpret_cast<void **(*)(void *)>(dlsym(game, "GetOpenGLEntryPoints")) : nullptr;
    void **table = getTable ? getTable(nullptr) : nullptr, *const wanted = library ? dlsym(library, name) : nullptr;
    if (!table || !wanted) return false;
    void **entry = std::find(table, table + kFunctions, wanted);
    if (entry == table + kFunctions) return false;
    *original = wanted;
    *entry = replacement;
    return true;
}

} // namespace platform
