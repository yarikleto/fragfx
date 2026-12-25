#include "hud.h"
#include "console.h"
#include "engine.h"

namespace {
std::string g_choice = "full";
}

namespace hud {

bool Set(const std::string &choice, std::string &error) {
    const bool full = choice == "full", killfeed = choice == "killfeed";
    if (!full && !killfeed && choice != "none") return error = "unknown HUD choice '" + choice + "'", false;
    // With the HUD off, the second variable still shows the kill feed.
    if (!engine::OverrideCvar("cl_drawhud", full) || !engine::OverrideCvar("cl_drawhud_force_deathnotices", killfeed))
        return error = "the HUD cannot be changed in this game version", false;
    g_choice = choice;
    return true;
}

void Command(const sdk::CCommand &args) {
    std::string error;
    if (args.argc != 2) console::Print("Usage: afx_hud full|killfeed|none (now: %s)\n", g_choice.c_str());
    else if (!Set(args.Arg(1), error)) console::Print("afx_hud: %s\n", error.c_str());
}

} // namespace hud
