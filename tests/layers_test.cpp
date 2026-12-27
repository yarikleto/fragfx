// The list of layers and what the game has to draw for it, without the game.
#include "../src/core/layers.h"
#include "../src/core/materials.h"
#include "../src/core/text.h"
#include <cstdio>

using namespace layers;

static int g_failed = 0;
static void Expect(const std::string &name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name.c_str());
    g_failed += !ok;
}
static std::string All(const List &list) {
    std::string all;
    for (const Layer &layer : list) all += (all.empty() ? "" : "; ") + Write(layer);
    return all;
}
static bool Do(List &list, const std::string &line, std::string &error) { return Edit(list, text::Words(line), error); }
static void Works(List &list, const std::string &line, const std::string &expected) {
    std::string error;
    const bool ok = Do(list, line, error);
    Expect(line + " -> " + All(list) + (ok ? "" : " (" + error + ")"), ok && All(list) == expected);
}
static void Refused(const List &list, const std::string &line, const std::string &part) {
    List changed = list;
    std::string error;
    const bool ok = Do(changed, line, error);
    Expect("refuses " + line + ": " + error, !ok && error.find(part) != std::string::npos && (part.empty() == error.empty()) && All(changed) == All(list));
}
static int Passes(const std::string &kinds) {
    List list;
    std::string error, line;
    for (const std::string &word : text::Words(kinds))
        if (word == ",") Expect(line, Read(list, line, error)), line.clear();
        else line += word + " ";
    Expect(line, Read(list, line, error));
    return MakePlan(list).Passes();
}

int main() {
    List list;
    Works(list, "add players", "players");
    Works(list, "add depth", "players; depth");
    Works(list, "add depth \"far away\"", "players; depth; depth name=\"far away\"");
    Works(list, "set \"far away\" far 9000", "players; depth; depth name=\"far away\" far=9000");
    Works(list, "set \"far away\" curve log", "players; depth; depth name=\"far away\" far=9000 curve=log");
    Works(list, "set depth as exr", "players; depth as=exr; depth name=\"far away\" far=9000 curve=log");
    Works(list, "set PLAYERS background green", "players background=green; depth as=exr; depth name=\"far away\" far=9000 curve=log");
    Works(list, "move depth 1", "depth as=exr; players background=green; depth name=\"far away\" far=9000 curve=log");
    Works(list, "move depth 3", "players background=green; depth name=\"far away\" far=9000 curve=log; depth as=exr");
    Works(list, "set depth as video", "players background=green; depth name=\"far away\" far=9000 curve=log; depth");
    Works(list, "set players record off", "players record=off background=green; depth name=\"far away\" far=9000 curve=log; depth");
    Works(list, "set players weapon off", "players record=off weapon=off background=green; depth name=\"far away\" far=9000 curve=log; depth");
    Works(list, "remove \"far away\"", "players record=off weapon=off background=green; depth");
    Works(list, "set players alpha premultiplied", "players record=off weapon=off background=green alpha=premultiplied; depth");

    for (const char *line : {"", "add", "add hud a b", "add hud \"\"", "remove", "remove a b", "move depth", "move depth 1 2", "set depth", "set depth far", "set depth far 1 2", "paint depth"})
        Refused(list, line, "");
    Refused(list, "add smoke", "clean, world, players, hud, mask, depth, world-depth, players-depth");
    Refused(list, "add depth", "already a layer 'depth'");
    Refused(list, "add hud Depth", "already a layer 'Depth'");
    for (const char *name : {"a/b", "all", "None", ".a", "a:b", "a*", "\" a\"", "\"a \"", "12345678901234567890123456789012345678901"})
        Refused(list, std::string("add hud ") + name, "cannot be the name");
    Refused(list, "remove fog", "There are: players, depth");
    Refused({}, "remove fog", "there are no layers");
    Refused(list, "move depth 0", "from 1 to 2");
    Refused(list, "move depth 3", "from 1 to 2");
    Refused(list, "move depth 1.5", "from 1 to 2");
    Refused(list, "set players far 3000", "record, weapon, background, alpha");
    Refused(list, "set players background blue", "clear, black, white, green");
    Refused(list, "set depth weapon maybe", "off, on");
    Refused(list, "set depth far 0", "from 1 to 100000");
    Refused(list, "set depth far x", "from 1 to 100000");
    Refused(list, "set depth near 3000", "near must be smaller than far");
    Refused(list, "set depth curve round", "linear, log, inverse");
    for (int i = int(list.size()); i < int(kMost); i++) {
        std::string error;
        Do(list, "add hud h" + std::to_string(i), error);
    }
    Refused(list, "add hud", "at most 8");
    Works(list, "remove all", "");

    std::string error;
    Expect("reads both limits together", Read(list, "depth near=4000 far=5000", error) && All(list) == "depth near=4000 far=5000");
    Expect("reads what it wrote", Read(list, "players name=\"my players\" weapon=off", error) && Write(list[1]) == "players name=\"my players\" weapon=off");
    for (const auto &[line, part] : {std::pair{"depth name=b near=5 far=4", "smaller"}, {"depth name=", "empty"}, {"depth name=b far", "value"}, {"depth name=b hud=on", "settings"}, {"", "kind"}, {"fog", "unknown"}})
        Expect(std::string("does not read ") + line + ": " + error, !Read(list, line, error) && list.size() == 2 && error.find(part) != std::string::npos);
    Expect("every kind has a value for every setting", [] {
        for (const std::string &kind : KindNames()) {
            List one;
            std::string why;
            if (!Read(one, kind, why)) return false;
            for (const std::string &setting : SettingsOf(one[0].kind))
                if (Value(one[0], setting).empty()) return false;
        }
        return true;
    }());

    Expect("nothing to draw without layers", MakePlan({}).Passes() == 0);
    Expect("clean and depth cost nothing", Passes("clean , depth , depth name=b weapon=off , clean name=c hud=on") == 0);
    Expect("the world is drawn once", Passes("world , world name=b hud=on , world-depth") == 1);
    Expect("mask needs two", Passes("mask") == 2);
    Expect("players needs the world too", Passes("players") == 3);
    Expect("players, mask and world share theirs", Passes("players , mask , world , players-depth , mask name=b weapon=off") == 3);
    Expect("the HUD needs two", Passes("hud , hud name=b background=black") == 2);
    Expect("all kinds", Passes("clean , world , players , hud , mask , depth , world-depth , players-depth") == 5);
    Expect("without the weapon", Passes("clean weapon=off , players weapon=off") == 4);
    List some;
    for (const char *line : {"clean", "hud record=off", "world"}) Read(some, line, error);
    Expect("layers only for looking at are not drawn for a recording", Drawings(some) == 2 && Recorded(some).size() == 2 && Drawings({some[1]}) == 1);
    using materials::Class;
    const struct { const char *name, *group, *shader; Class expected; } kMaterials[] = { // as the game has them
        {"buildings/trim10", "World textures", "LightmappedGeneric", Class::World},
        {"effects/metalrail011a", "World textures", "LightmappedGeneric", Class::World},
        {"models/props/de_vertigo/fanblade", "Model textures", "VertexLitGeneric", Class::World},
        {"models/player/contactshadows/contactshadow_leftfoot", "Model textures", "DecalModulate", Class::World},
        {"___error", "Other textures", "UnlitGeneric", Class::World},
        {"models/player/custom_player/any", "Model textures", "VertexLitGeneric", Class::Figure},
        {"anything", "Other textures", "Character", Class::Figure},
        {"models/weapons/v_models/rif_ak47/ak47", "Model textures", "VertexLitGeneric", Class::Figure},
        {"cs_custom_material_12", "Other textures", "CustomWeapon", Class::Figure},
        {"decals/flesh/blood5", "Decal textures", "DecalModulate_dx9", Class::Figure},
        {"dev/scope_mask", "Model textures", "UnlitGeneric", Class::Figure},
        {"particle/vistasmokev1/vistasmokev1_smokegrenade", "Other textures", "Spritecard", Class::Effect},
        {"vgui/white", "VGUI textures", "UnlitGeneric", Class::Screen},
        {"dev/clearalpha", "Other textures", "UnlitGeneric", Class::Screen},
        {"dev/glow_color", "Precached", "UnlitGeneric", Class::Glow},
        {"dev/halo_add_to_screen", "Precached", "screenspace_general_dx9", Class::Glow},
        {"__depthwrite000", "Other textures", "DepthWrite", Class::Special},
        {"engine/occlusionproxy", "Precached", "Occlusion_DX9", Class::Special},
    };
    for (const auto &m : kMaterials) Expect(m.name, materials::ClassOf(m.name, m.group, m.shader) == m.expected);
    return g_failed != 0;
}
