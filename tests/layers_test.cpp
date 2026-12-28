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

    Works(list, "set players format prores4444,PNG", "players record=off format=prores4444,png weapon=off background=green alpha=premultiplied; depth");
    Works(list, "set players format default", "players record=off weapon=off background=green alpha=premultiplied; depth");
    Refused(list, "set players format a,,b", "'' is not the name of a format");
    Refused(list, "set players format a,a", "twice");
    Works(list, "set depth format png", "players record=off weapon=off background=green alpha=premultiplied; depth format=png");
    Refused(list, "set depth as exr", "no other format");
    Works(list, "set depth format default", "players record=off weapon=off background=green alpha=premultiplied; depth");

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
    Refused(list, "set players far 3000", "record, format, weapon, background, alpha");
    Refused(list, "set players background blue", "clear, black, white, green");
    Refused(list, "set depth weapon maybe", "off, on");
    Refused(list, "set depth far 0", "from 1 to 100000");
    Refused(list, "set depth far x", "from 1 to 100000");
    Refused(list, "set players bloom off", "record, format, weapon, background, alpha");
    Refused(list, "set depth near 3000", "near must be smaller than far");
    Refused(list, "set depth curve round", "linear, log, inverse");
    for (int i = int(list.size()); i < int(kMost); i++) {
        std::string error;
        Do(list, "add hud h" + std::to_string(i), error);
    }
    Refused(list, "add hud", "at most 8");
    Works(list, "remove all", "");

    Works(list, "add clean", "clean");
    Works(list, "set clean bloom off", "clean bloom=off");
    Works(list, "set clean sharp-to 400", "clean bloom=off sharp-to=400");
    Works(list, "set clean blur on", "clean bloom=off blur=on sharp-to=400");
    Works(list, "set clean smoke-veil 0.25", "clean bloom=off blur=on sharp-to=400 smoke-veil=0.25");
    Works(list, "set clean hidden-parts on", "clean bloom=off blur=on sharp-to=400 smoke-veil=0.25 hidden-parts=on");
    Works(list, "set clean variables mat_postprocess_enable=0,r_drawdecals=0",
          "clean bloom=off blur=on sharp-to=400 smoke-veil=0.25 hidden-parts=on variables=mat_postprocess_enable=0,r_drawdecals=0");
    Refused(list, "set clean blurred-until 5", "must grow in this order");
    Refused(list, "set clean blurred-from 300", "sharp-to 400");
    Refused(list, "set clean blur-size 11", "from 0 to 10");
    Refused(list, "set clean smoke-veil 2", "from 0 to 1");
    Refused(list, "set clean variables sv_cheats=1", "not a variable of the picture");
    Works(list, "remove all", "");
    Works(list, "add clean", "clean");
    Works(list, "rule add clean part=map color=#000000", "clean [part=map color=#000000]");
    Works(list, "rule add clean look=hide", "clean [part=map color=#000000] [look=hide]");
    Works(list, "rule move CLEAN 2 1", "clean [look=hide] [part=map color=#000000]");
    Works(list, "rule edit clean 1 part=sky", "clean [part=sky look=hide] [part=map color=#000000]");
    Works(list, "rule remove clean 1", "clean [part=map color=#000000]");
    for (const char *line : {"rule", "rule add", "rule add clean", "rule paint clean", "rule move clean 1", "rule clear clean all"}) Refused(list, line, "");
    Refused(list, "rule add fog look=hide", "There are: clean");
    Refused(list, "rule remove clean 2", "from 1 to 1");
    Works(list, "rule clear clean", "clean");
    Works(list, "add mask", "clean; mask");
    Works(list, "add hud", "clean; mask; hud");
    Refused(list, "rule add mask part=map color=#000000", "only show, hide or cover");
    Works(list, "rule add mask player=watched look=cover", "clean; mask [player=watched look=cover]; hud");
    Refused(list, "rule add hud look=hide", "hud layer has no rules");
    Expect("kinds with rules", HasRules(Kind::Clean) && HasRules(Kind::Depth) && !HasRules(Kind::Hud));
    Works(list, "remove all", "");
    Works(list, "add clean", "clean");
    Works(list, "set clean effects \"/my presets/film.ini\"", "clean effects=\"/my presets/film.ini\"");
    list[0].effects.changes = {{"Add.fx", "Amount", "0.5"}};
    Works(list, "set clean bloom off", "clean bloom=off effects=\"/my presets/film.ini\" change=\"Add.fx Amount 0.5\"");
    Works(list, "set clean effects /b.ini", "clean bloom=off effects=\"/b.ini\"");
    Works(list, "set clean effects off", "clean bloom=off");
    Works(list, "add mask", "clean bloom=off; mask");
    Refused(list, "set mask effects /b.ini", "record, format, weapon");
    Refused(list, "set clean effects \"\"", "path of a preset");
    Expect("kinds with effects", HasEffects(Kind::Clean) && HasEffects(Kind::World) && !HasEffects(Kind::Players));
    list.clear();

    std::string error;
    Expect("reads both limits together", Read(list, "depth near=4000 far=5000", error) && All(list) == "depth near=4000 far=5000");
    Expect("reads what it wrote", Read(list, "players name=\"my players\" weapon=off", error) && Write(list[1]) == "players name=\"my players\" weapon=off");
    for (const auto &[line, part] : {std::pair{"depth name=b near=5 far=4", "smaller"}, {"depth name=", "empty"}, {"depth name=b far", "value"}, {"depth name=b hud=on", "settings"}, {"", "kind"}, {"fog", "unknown"}, {"clean name=b [part=map", "end with ]"},
                                     {"clean name=b []", "rule 1: it is empty"}, {"clean name=b [look=hide] [part=wall]", "rule 2: part must be one of"}, {"mask name=b [opacity=0]", "only show"}})
        Expect(std::string("does not read ") + line + ": " + error, !Read(list, line, error) && list.size() == 2 && error.find(part) != std::string::npos);
    const std::string withRules = "clean name=\"a [b]\" blur=on [material=\"a b*\" team=ct tint=#ff0000 opacity=0.5] [look=hide]";
    List again;
    Expect("reads rules it wrote", Read(again, withRules, error) && Write(again[0]) == withRules);
    const std::string withEffects = "world effects=\"/a [b]/film.ini\" folder=\"/more effects\" change=\"Add@Add.fx off\" change=\"My Add.fx Shade 1,0.5,0\" [part=map look=hide]";
    again.clear();
    Expect("reads effects it wrote", Read(again, withEffects, error) && Write(again[0]) == withEffects && again[0].effects.changes.size() == 2 && again[0].effects.changes[1].effect == "My Add.fx");
    for (const auto &[line, part] : {std::pair{"clean name=b change=\"Add.fx Amount 1\"", "need a preset"}, {"clean name=b effects=/a.ini change=Add", "not a change"}, {"hud effects=/a.ini", "settings"}})
        Expect(std::string("does not read ") + line + ": " + error, !Read(again, line, error) && again.size() == 1 && error.find(part) != std::string::npos);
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
    const std::string kLook = " [part=map look=hide]", kPlayer = " [player=watched] [part=players look=cover]";
    Expect("a look needs a drawing of its own", Passes("clean" + kLook) == 1 && Passes("clean bloom=off") == 1 && Passes("clean hidden-parts=on hud=on") == 1);
    Expect("clean and depth share it", Passes("clean" + kLook + " , depth" + kLook) == 1 && Passes("depth" + kLook) == 1);
    Expect("the world with a look", Passes("world" + kLook + " , world-depth" + kLook) == 1 && Passes("world" + kLook + " , world name=b") == 2);
    Expect("mask with a look", Passes("mask" + kLook + " , players-depth" + kLook) == 2);
    Expect("players with a look need all", Passes("players" + kLook) == 4);
    Expect("then the others cost nothing more",
           Passes("players" + kLook + " , clean" + kLook + " , depth" + kLook + " , world" + kLook + " , world-depth" + kLook + " , mask" + kLook + " , players-depth" + kLook) == 4);
    Expect("covered players need a world of their own", Passes("players" + kPlayer + " , players name=b") == 7 && Passes("players" + kPlayer + " , world") == 5);
    Expect("other rules for players share the usual world", Passes("players [player=watched color=#ff0000] , players name=b") == 6 && Passes("players [part=figures look=hide] , world") == 4);
    Expect("the same look twice is drawn once", Passes("clean" + kLook + " , clean name=b weapon=on" + kLook) == 1);
    Expect("another look is not", Passes("clean" + kLook + " , clean name=b [part=sky look=hide]") == 2);
    Expect("distances of a blur that is off change nothing", Passes("clean sharp-to=400") == 0 && Passes("clean blur=on sharp-to=400 , clean name=b blur=on") == 2);
    Expect("effects cost no drawing", Passes("clean effects=/a.ini , clean name=b , world effects=/a.ini , world name=c") == 1);
    Expect("effects under the HUD do", Passes("clean effects=/a.ini hud=on") == 1 && Passes("clean effects=/a.ini hud=on , clean name=b effects=/b.ini hud=on") == 2);
    List some;
    for (const char *line : {"clean", "hud record=off", "world"}) Read(some, line, error);
    Expect("layers only for looking at are not drawn for a recording", Drawings(some) == 2 && Recorded(some).size() == 2 && Drawings({some[1]}) == 1);
    using materials::Class;
    const struct { const char *name, *group, *shader; Class expected; } kMaterials[] = {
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
    Expect("plans tell what they have", [] {
        List both, one;
        std::string why;
        for (const char *line : {"clean", "mask [part=map look=hide]"}) Read(both, line, why);
        Read(one, "mask [part=map look=hide]", why);
        List plain, withEffects, others;
        for (const auto &[into, line] : {std::pair{&plain, "clean"}, {&withEffects, "clean effects=/a.ini"}, {&others, "clean effects=/a.ini change=\"a.fx b 1\""}}) Read(*into, line, why);
        if (!MakePlan(withEffects).Has(MakePlan(plain)) || MakePlan(plain).Has(MakePlan(withEffects)) || MakePlan(others).Has(MakePlan(withEffects))) return false;
        return MakePlan(both).Has(MakePlan(one)) && !MakePlan(one).Has(MakePlan(both)) && MakePlan(one).Find(one[0].look) && !MakePlan({}).Find(one[0].look);
    }());
    return g_failed != 0;
}
