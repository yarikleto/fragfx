// Rules, variables and parts of the picture, without the game.
#include "../src/core/looks.h"
#include "../src/core/text.h"
#include <cstdio>

using namespace looks;
using materials::Part;

static int g_failed = 0;
static void Expect(const std::string &name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name.c_str());
    g_failed += !ok;
}
static std::string All(const Rules &rules) {
    std::string all;
    for (const Rule &rule : rules) all += (all.empty() ? "" : "; ") + Write(rule);
    return all;
}
static void Works(Rules &rules, const std::string &line, const std::string &expected) {
    std::string error;
    const bool ok = Edit(rules, text::Words(line), Allowed::All, error);
    Expect(line + " -> " + All(rules) + (ok ? "" : " (" + error + ")"), ok && All(rules) == expected);
}
static void Refused(const Rules &rules, const std::string &line, const std::string &part, Allowed allowed = Allowed::All) {
    Rules changed = rules;
    std::string error;
    const bool ok = Edit(changed, text::Words(line), allowed, error);
    Expect("refuses " + line + ": " + error, !ok && error.find(part) != std::string::npos && part.empty() == error.empty() && All(changed) == All(rules));
}
static void Variable(const std::string &text, const std::string &expected) {
    Variables variables;
    std::string error;
    const bool ok = ReadVariables(text, variables, error);
    Expect("variables " + text + " -> " + (ok ? Write(variables) : error), (ok ? Write(variables) : error).find(expected) != std::string::npos);
}

int main() {
    Rules rules;
    Works(rules, "add player=76561198000000001", "player=76561198000000001 look=show");
    Works(rules, "add part=players look=cover", "player=76561198000000001 look=show; part=players look=cover");
    Works(rules, "move 2 1", "part=players look=cover; player=76561198000000001 look=show");
    Works(rules, "edit 1 look=show color=#FF8000", "part=players color=#ff8000; player=76561198000000001 look=show");
    Works(rules, "edit 1 -color tint=#00ff00 opacity=0.5", "part=players tint=#00ff00 opacity=0.5; player=76561198000000001 look=show");
    Works(rules, "edit 1 -tint -opacity -part team=ct swap=dev/white", "team=ct swap=dev/white; player=76561198000000001 look=show");
    Works(rules, "remove 2", "team=ct swap=dev/white");
    Works(rules, "clear", "");
    Works(rules, "add material=\"a b*\" group=\"World textures\" shader=Character model=*leet* player=#12 team=t look=hide",
          "material=\"a b*\" group=\"World textures\" shader=Character model=*leet* player=#12 team=t look=hide");
    Works(rules, "edit 1 -material -group -shader -model -team player=key:3 -look", "player=key:3 look=show");
    Works(rules, "edit 1 player=watched color=#000000 opacity=0", "player=watched color=#000000 opacity=0");
    Works(rules, "edit 1 opacity=1 look=hide", "player=watched look=hide color=#000000");
    Works(rules, "clear", "");
    Works(rules, "clear", "");
    Refused(rules, "remove 1", "no rules");
    Works(rules, "add look=hide", "look=hide");

    for (const char *line : {"", "add", "edit 1", "remove", "remove 1 2", "move 1", "clear 1", "list"}) Refused(rules, line, "");
    Refused(rules, "edit 2 look=show", "from 1 to 1");
    Refused(rules, "move 1 0", "from 1 to 1");
    Refused(rules, "remove 1.5", "from 1 to 1");
    Refused(rules, "add part=wall", "map, sky, props");
    Refused(rules, "add look=gone", "show, hide, cover");
    Refused(rules, "add size=3", "unknown option 'size'. There are: part, material");
    Refused(rules, "add part", "needs a value");
    for (const char *color : {"red", "#ff", "#ff80000", "ff8000", "#gg0000", "#+12345"}) Refused(rules, std::string("add color=") + color, "like #ff8000");
    for (const char *opacity : {"2", "-1", "x", "nan"}) Refused(rules, std::string("add opacity=") + opacity, "from 0 to 1");
    for (const char *player : {"none", "Anna", "#0", "123", "clip"}) Refused(rules, std::string("add player=") + player, "a SteamID64");
    Refused(rules, "add team=red", "t or ct");
    Refused(rules, "add material=", "with * for any text");
    Refused(rules, "add material=a[1]", "with * for any text");
    Refused(rules, "add swap=dev/*", "without *");
    Refused(rules, "add color=#ffffff tint=#ffffff", "not both");
    Refused(rules, "add part=map color=#ffffff", "only show, hide or cover", Allowed::Shown);
    Refused(rules, "add part=map swap=dev/white", "only show, hide or cover", Allowed::Shown);
    Refused(rules, "add look=hide", "hud layer has no rules", Allowed::None);
    for (size_t i = rules.size(); i < kMostRules; i++) {
        std::string error;
        Edit(rules, {"add", "look=hide"}, Allowed::All, error);
    }
    Refused(rules, "add look=hide", "at most 32");

    auto fits = [](const char *words, Part part, const char *name) {
        Rules one;
        std::string error;
        return Edit(one, text::Words(std::string("add ") + words), Allowed::All, error) && Fits(one[0], part, name, "Other textures", "Spritecard");
    };
    Expect("fits everything", fits("look=hide", Part::Map, "a") && fits("look=hide", Part::Other, "a"));
    Expect("but no steps of the game", !fits("look=hide", Part::None, "dev/engine_post") && !fits("material=dev/*", Part::None, "dev/engine_post"));
    Expect("fits a part", fits("part=particles", Part::Particles, "a") && !fits("part=particles", Part::Map, "a"));
    Expect("fits a name", fits("material=*SMOKE*", Part::Particles, "particle/smoke1/smoke1") && !fits("material=smoke", Part::Particles, "particle/smoke1/smoke1"));
    Rules figures;
    std::string why;
    Edit(figures, {"add", "part=figures", "look=cover"}, Allowed::All, why);
    Expect("figures are players and what they carry", Fits(figures[0], Part::Weapons, "models/weapons/w_models/w_snip_awp/awp", "Model textures", "VertexLitGeneric") &&
           Fits(figures[0], Part::Decals, "decals/flesh/blood5", "Decal textures", "DecalModulate_dx9") && !Fits(figures[0], Part::Map, "a", "World textures", "b") &&
           !Fits(figures[0], Part::Decals, "decals/blood1", "Decal textures", "DecalModulate_dx9"));
    Expect("all of it has to fit", fits("group=other* shader=sprite*", Part::Map, "a") && !fits("group=other* shader=world", Part::Map, "a"));

    Variable("none", "none");
    Variable("mat_postprocess_enable=0", "mat_postprocess_enable=0");
    Variable("mat_force_tonemap_scale=1.25,r_drawdecals=0,r_drawdecals=1", "mat_force_tonemap_scale=1.25,r_drawdecals=1");
    Variable("sv_cheats=1", "not a variable of the picture");
    Variable("mat_postprocess_enable", "must be none, or written like");
    Variable("mat_a=1,", "must be none, or written like");
    Variable("mat_a=1;quit=1", "needs a number");
    Variable("mat_a b=1", "not a variable of the picture");
    Variable("mat_queue_mode=2", "cannot change while a picture is drawn");
    std::string many;
    for (size_t i = 0; i <= kMostVariables; i++) many += (i ? ",r_" : "r_") + std::to_string(i) + "=1";
    Variable(many, "at most 16");

    auto look = [](std::vector<std::string> lines) {
        Look made;
        std::string error;
        for (const std::string &line : lines) Edit(made.rules, text::Words("add " + line), Allowed::All, error);
        return made;
    };
    Expect("the same look", Same(look({"color=#ff0000"}), look({"color=#FF0000"})) && !Same(look({"color=#ff0000"}), look({"tint=#ff0000"})) && !Same(look({"look=hide"}), look({})));
    Expect("order counts", !Same(look({"part=map look=hide", "part=sky look=hide"}), look({"part=sky look=hide", "part=map look=hide"})));
    Expect("rules for players only", KeepsWorld(look({"player=watched", "team=t look=hide", "part=weapons look=hide", "part=figures color=#ff0000"})) && KeepsWorld({}));
    Expect("rules for more", !KeepsWorld(look({"look=hide"})) && !KeepsWorld(look({"part=map look=hide"})) && !KeepsWorld(look({"model=*leet*"})) && !KeepsWorld(look({"part=figures look=cover"})));

    const struct { const char *name, *group, *shader; Part expected; } kMaterials[] = { // as the game has them
        {"wood/woodtrim_ext_02", "World textures", "LightmappedGeneric", Part::Map},
        {"effects/metalrail011a", "World textures", "LightmappedGeneric", Part::Map},
        {"skybox/sky_dustup", "SkyBox textures", "UnlitGeneric", Part::Sky},
        {"models/props_windows/windows_urban01", "StaticProp textures", "VertexLitGeneric", Part::Props},
        {"models/props_office/office_props", "Model textures", "VertexLitGeneric", Part::Models},
        {"cable/rope", "Other textures", "SplineRope", Part::Ropes},
        {"cable/rope_shadowdepth", "Precached", "SplineRope", Part::None},
        {"decals/blood1", "Decal textures", "DecalModulate_dx9", Part::Decals},
        {"decals/flesh/blood5", "Decal textures", "DecalModulate_dx9", Part::Decals},
        {"models/player/contactshadows/contactshadow_leftfoot", "Model textures", "DecalModulate", Part::Decals},
        {"anything", "Other textures", "Character", Part::Players},
        {"models/weapons/v_models/arms/glove_fingerless/glove_fingerless", "Model textures", "VertexLitGeneric", Part::Players},
        {"models/weapons/w_models/w_snip_awp/awp", "Model textures", "VertexLitGeneric", Part::Weapons},
        {"models/weapons/w_models/w_eq_grenades/smoke_grenade", "StaticProp textures", "VertexLitGeneric", Part::Weapons},
        {"cs_custom_material_12", "Other textures", "CustomWeapon", Part::Weapons},
        {"models/weapons/stattrack/stattrak_module", "Model textures", "VertexLitGeneric", Part::StatTrak},
        {"models/weapons/shared/shells/shells", "Model textures", "VertexLitGeneric", Part::Shells},
        {"sticker_rif_ak47", "Other textures", "WeaponDecal", Part::Stickers},
        {"particle/shells/particle_shells", "Other textures", "Spritecard", Part::ShellSmoke},
        {"particle/vistasmokev1/vistasmokev1_smokegrenade", "Other textures", "Spritecard", Part::Particles},
        {"sprites/light_glow02_rendermode_9", "ClientEffect textures", "Sprite_DX9", Part::Sprites},
        {"effects/overlaysmoke", "Precached", "UnlitGeneric", Part::Overlays},
        {"vgui_white", "Other textures", "UnlitGeneric", Part::Screens},
        {"dev/glow_color", "Precached", "UnlitGeneric", Part::Outlines},
        {"__utilvertexcolorignorez", "Other textures", "UnlitGeneric", Part::Outlines},
        {"__utilwireframeignorez", "Other textures", "Wireframe", Part::Outlines},
        {"__utilvertexcolor", "Other textures", "UnlitGeneric", Part::None},
        {"engine/writez", "Other textures", "WriteZ_DX9", Part::DepthOnly},
        {"___error", "Other textures", "UnlitGeneric", Part::Missing},
        {"tools/any", "Other textures", "UnlitGeneric", Part::Other},
        {"dev/player_visibility", "Other textures", "screenspace_general_dx9", Part::None},
        {"dev/engine_post", "Precached", "Engine_Post_dx9", Part::None},
        {"engine/writestencil", "Other textures", "WriteStencil_DX9", Part::None},
        {"__depthwrite000", "Other textures", "DepthWrite", Part::None},
    };
    for (const auto &m : kMaterials) Expect(m.name, materials::PartOf(m.name, m.group, m.shader) == m.expected);
    Expect("every part has a name", materials::PartNames().size() == size_t(Part::None));
    return g_failed != 0;
}
