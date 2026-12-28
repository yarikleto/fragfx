#include "materials.h"
#include <cstring>
#include <initializer_list>

namespace materials {
namespace {
bool Begins(const char *text, std::initializer_list<const char *> parts) {
    for (const char *part : parts)
        if (!strncmp(text, part, strlen(part))) return true;
    return false;
}
} // namespace

const std::vector<std::string> &PartNames() {
    static const std::vector<std::string> names = {
        "map", "sky", "props", "ropes", "decals", "players", "weapons", "shells", "stickers", "stattrak", "models", "particles", "sprites", "overlays",
        "shell-smoke", "depth-only", "screens", "outlines", "missing", "other", "figures"};
    return names;
}

bool IsFigure(Part part) {
    return part == Part::Players || part == Part::Weapons || part == Part::Shells || part == Part::Stickers || part == Part::StatTrak ||
           part == Part::ShellSmoke || part == Part::Figures;
}

// Boxes along the way of a thrown grenade. The game draws them for spectators, together with the outlines.
bool IsTrail(const char *name) { return Begins(name, {"__utilvertexcolorignorez", "__utilwireframeignorez"}); }

Part PartOf(const char *name, const char *group, const char *shader) {
    auto isIn = [&](const char *wanted) { return !strcmp(group, wanted); };
    if (!strcmp(name, "___error")) return Part::Missing;
    if (!strcasecmp(shader, "Character")) return Part::Players;
    if (Begins(name, {"models/player/contactshadows/"})) return Part::Decals;
    if (Begins(name, {"models/player/", "models/weapons/w_models/arms/", "models/weapons/v_models/arms/"})) return Part::Players;
    if (Begins(name, {"models/weapons/stattrack/"})) return Part::StatTrak;
    if (Begins(name, {"models/weapons/shared/shells/", "models/shells/"})) return Part::Shells;
    if (Begins(name, {"models/weapons/", "cs_custom_material_", "dev/scope_mask"})) return Part::Weapons;
    if (Begins(name, {"particle/shells/"})) return Part::ShellSmoke;
    if (Begins(name, {"sticker_"})) return Part::Stickers;
    if (Begins(name, {"decals/flesh/"})) return Part::Decals;
    if (isIn("World textures")) return Part::Map;
    if (isIn("ClientEffect textures")) return Part::Sprites;
    if (isIn("Particle textures") || Begins(name, {"particle/"})) return Part::Particles;
    if (Begins(name, {"effects/"})) return Part::Overlays;
    if (isIn("VGUI textures") || Begins(name, {"vgui"}) || strstr(name, "panorama")) return Part::Screens;
    if (isIn("Decal textures")) return Part::Decals;
    if (isIn("SkyBox textures")) return Part::Sky;
    if (isIn("StaticProp textures")) return Part::Props;
    if (isIn("Model textures")) return Part::Models;
    if (!strcmp(name, "dev/glow_color") || IsTrail(name)) return Part::Outlines;
    if (!strcmp(name, "engine/writez")) return Part::DepthOnly;
    if (Begins(name, {"dev/", "__", "engine/", "cable/rope_shadowdepth"})) return Part::None;
    return Begins(name, {"cable/"}) ? Part::Ropes : Part::Other;
}

bool CanSwap(const char *shader, const char *other) {
    auto isSpecial = [](const char *name) { return !strncasecmp(name, "Spline", 6) || !strncasecmp(name, "Sprite", 6); };
    return !strcasecmp(shader, other) || (!isSpecial(shader) && !isSpecial(other));
}

Class ClassOf(const char *name, const char *group, const char *shader) {
    const Part part = PartOf(name, group, shader);
    if (IsFigure(part) || Begins(name, {"decals/flesh/", "dev/player_visibility", "dev/scope"})) return Class::Figure;
    switch (part) {
    case Part::Particles:
    case Part::Sprites:
    case Part::Overlays: return Class::Effect;
    case Part::Screens: return Class::Screen;
    case Part::Outlines: return Class::Glow;
    case Part::DepthOnly: return Class::Special;
    case Part::None: break;
    default: return Class::World;
    }
    if (Begins(name, {"dev/glow_", "dev/halo_"})) return Class::Glow;
    if (Begins(name, {"dev/"})) return Class::Screen;
    return Begins(name, {"cable/"}) ? Class::World : Class::Special;
}

} // namespace materials
