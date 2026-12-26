#include "background.h"
#include "engine.h"
#include <cstdlib>
#include <string>

namespace {
int g_reasons = 0;

bool Override(const char *name, bool on) {
    std::string users;
    return engine::GetCvar(name, users) && engine::OverrideCvar(name, on ? 0 : atoi(users.c_str()));
}
bool Apply() {
    Override("engine_no_focus_sleep", g_reasons);
    return Override("snd_mute_losefocus", g_reasons);
}
} // namespace

namespace background {

bool Keep(Reason reason, bool on) {
    g_reasons = on ? g_reasons | reason : g_reasons & ~reason;
    return Apply();
}

// The game reads its settings file some time after its start, which sets the variables back.
void OnTick() {
    static int passes = 0;
    if (g_reasons && ++passes % 500 == 0) Apply();
}

} // namespace background
