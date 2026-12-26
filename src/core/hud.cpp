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

const std::string &Choice() { return g_choice; }

std::string Command(const sdk::CCommand &args) {
    std::string error;
    if (args.argc == 1) console::Print("afx_hud: %s\n", g_choice.c_str());
    else if (args.argc != 2) error = "Usage: afx_hud full|killfeed|none";
    else Set(args.Arg(1), error);
    return error;
}

} // namespace hud
