#include "hud.h"
#include "console.h"
#include "engine.h"
#include <cstdlib>

namespace {
std::string g_choice = "full";
}

namespace hud {

bool Set(const std::string &choice, std::string &error) {
    const bool full = choice == "full", crosshair = choice == "crosshair", killfeed = choice == "killfeed";
    if (!full && !crosshair && !killfeed && choice != "none") return error = "unknown HUD choice '" + choice + "'", false;
    // With the HUD off, the second variable still shows the kill feed.
    std::string users;
    if (!engine::GetCvar("cl_draw_only_deathnotices", users) ||
        !engine::OverrideCvar("cl_draw_only_deathnotices", crosshair ? 1 : atoi(users.c_str())) ||
        !engine::OverrideCvar("cl_drawhud", full || crosshair) || !engine::OverrideCvar("cl_drawhud_force_deathnotices", killfeed))
        return error = "the HUD cannot be changed in this game version", false;
    g_choice = choice;
    return true;
}

const std::string &Choice() { return g_choice; }

std::string Command(const sdk::CCommand &args) {
    std::string error;
    if (args.argc == 1) console::Print("afx_hud: %s\n", g_choice.c_str());
    else if (args.argc != 2) error = "Usage: afx_hud full|crosshair|killfeed|none";
    else Set(args.Arg(1), error);
    return error;
}

} // namespace hud
