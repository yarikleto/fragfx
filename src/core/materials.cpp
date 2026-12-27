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

Class ClassOf(const char *name, const char *group, const char *shader) {
    auto isIn = [&](const char *wanted) { return !strcmp(group, wanted); };
    if (!strcasecmp(shader, "Character")) return Class::Figure;
    if (Begins(name, {"models/player/contactshadows/"})) return Class::World;
    if (Begins(name, {"models/player/", "models/weapons/", "models/shells/", "particle/shells/", "decals/flesh/", "dev/player_visibility",
                      "dev/scope", "cs_custom_material_", "sticker_"}))
        return Class::Figure;
    if (isIn("World textures")) return Class::World;
    if (isIn("ClientEffect textures") || isIn("Particle textures") || Begins(name, {"particle/", "effects/"})) return Class::Effect;
    if (isIn("VGUI textures") || Begins(name, {"vgui"}) || strstr(name, "panorama")) return Class::Screen;
    if (isIn("Decal textures") || isIn("SkyBox textures") || isIn("StaticProp textures") || isIn("Model textures"))
        return Class::World;
    if (!strcmp(name, "___error")) return Class::World;
    if (Begins(name, {"dev/glow_", "dev/halo_"})) return Class::Glow;
    if (Begins(name, {"dev/"})) return Class::Screen;
    return Begins(name, {"__", "engine/"}) ? Class::Special : Class::World;
}

} // namespace materials
