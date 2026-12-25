// Entry point of libafx.dylib, loaded into csgo_osx64 with DYLD_INSERT_LIBRARIES.
#include "../../core/camera.h"
#include "../../core/console.h"
#include "../../core/engine.h"
#include "../../core/jobs.h"
#include "../../core/recorder.h"
#include "../../core/stats.h"
#include "rebind.h"
#include <crt_externs.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <unistd.h>

namespace platform {
sdk::CreateInterfaceFn FindFactory(const char *module) {
    void *lib = dlopen((std::string(module) + ".dylib").c_str(), RTLD_NOW | RTLD_NOLOAD);
    return lib ? reinterpret_cast<sdk::CreateInterfaceFn>(dlsym(lib, "CreateInterface")) : nullptr;
}
} // namespace platform

namespace {

using PollEventFn = int (*)(void *);
using SwapWindowFn = void (*)(void *);
PollEventFn g_pollEvent = nullptr;
SwapWindowFn g_swapWindow = nullptr;

// Called by the engine's main loop: safe place for anything that touches engine state.
int HookPollEvent(void *event) {
    static bool initialized = false;
    // The engine and client must have finished connecting their interfaces first.
    if (!initialized && stats::frames.load() > 0) {
        initialized = true;
        if (console::Init()) console::Print("afx-mac %s loaded. Type afx_version in the console.\n", AFX_VERSION);
        if (!camera::Init()) console::Print("afx_cam: the camera is not available in this game version.\n");
        atexit(recorder::OnExit);
    }
    if (initialized) {
        jobs::OnTick();
        camera::OnTick();
    }
    recorder::OnTick();
    stats::ticks++;
    int available;
    do available = g_pollEvent(event);
    while (available && event && camera::OnEvent(event)); // events for the camera are kept from the game
    return available;
}

// Called once per presented frame, possibly on the render thread.
void HookSwapWindow(void *window) {
    stats::frames++;
    recorder::OnFrame(window);
    g_swapWindow(window);
}

void OnImageAdded(const mach_header *header, intptr_t slide) {
    Dl_info info;
    if (!dladdr(header, &info) || !info.dli_fname) return;
    const char *name = strrchr(info.dli_fname, '/');
    if (strcmp(name ? name + 1 : info.dli_fname, "launcher.dylib")) return;

    auto *h = reinterpret_cast<const mach_header_64 *>(header);
    int poll = RebindImport(h, slide, "SDL_PollEvent", (void *)HookPollEvent, (void **)&g_pollEvent);
    int swap = RebindImport(h, slide, "SDL_GL_SwapWindow", (void *)HookSwapWindow, (void **)&g_swapWindow);
    fprintf(stderr, "[afx-mac] launcher.dylib hooked: SDL_PollEvent=%d SDL_GL_SwapWindow=%d\n", poll, swap);
}

bool HasArg(const char *wanted) {
    char **argv = *_NSGetArgv();
    for (int i = 1; i < *_NSGetArgc(); i++)
        if (!strcmp(argv[i], wanted)) return true;
    return false;
}

__attribute__((constructor)) void Start() {
    const char *prog = getprogname();
    if (!prog || strcmp(prog, "csgo_osx64")) return;
    unsetenv("DYLD_INSERT_LIBRARIES"); // do not leak into child processes
    if (!HasArg("-insecure")) {
        fprintf(stderr, "[afx-mac] refusing to load: CS:GO must be started with -insecure\n");
        _exit(1);
    }
    _dyld_register_func_for_add_image(OnImageAdded);
}

} // namespace
