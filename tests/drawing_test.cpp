// Finds the drawing functions in the real files of the game, without starting it.
#include "../src/core/engine.h"
#include "../src/core/passes.h"
#include "../src/platform/class_table.h"
#include <cstdio>
#include <dlfcn.h>
#include <vector>

engine::Demo engine::GetDemo() { return {}; }
bool engine::StopFrameTime(bool) { return true; }
std::vector<engine::Player> engine::GetPlayers() { return {}; }
int engine::GetWatchedUserId() { return 0; }
void *engine::GetEntity(int) { return nullptr; }
bool engine::GetCvarNumber(const char *, double &) { return false; }
bool engine::OverrideCvar(const char *, double) { return false; }
sdk::CreateInterfaceFn platform::FindFactory(const char *module) {
    void *file = dlopen((std::string(module) + ".dylib").c_str(), RTLD_NOW | RTLD_NOLOAD);
    return file ? reinterpret_cast<sdk::CreateInterfaceFn>(dlsym(file, "CreateInterface")) : nullptr;
}

constexpr int kEntries = 60;
static int g_failed = 0;
static void Expect(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_failed += !ok;
}

int main() {
    for (const char *file : {"libtier0.dylib", "libvstdlib.dylib", "materialsystem.dylib", "panorama.dylib", "engine.dylib", "client.dylib"})
        if (!dlopen(file, RTLD_NOW | RTLD_GLOBAL)) return fprintf(stderr, "%s\n", dlerror()), 1;
    void **view = platform::FindClassTable("client", "13CCSViewRender", 0), **context = platform::FindClassTable("materialsystem", "17CMatRenderContext", 0);
    Expect("finds the view and the materials", view && context);
    if (g_failed) return 1;
    const std::vector<void *> viewBefore(view, view + kEntries), contextBefore(context, context + kEntries);
    auto replaced = [](void **table, const std::vector<void *> &before) {
        int count = 0;
        for (int i = 0; i < kEntries; i++) count += table[i] != before[i] && !platform::InSameFile(table, table[i]);
        return count;
    };
    Expect("replaces everything", passes::Hook());
    Expect("four functions of the view are ours", replaced(view, viewBefore) == 4);
    Expect("two functions of the materials are ours", replaced(context, contextBefore) == 2);
    return g_failed != 0;
}
