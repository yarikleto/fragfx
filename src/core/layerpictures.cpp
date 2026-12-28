#include "layerpictures.h"
#include <cstring>
#include <utility>

namespace layerpictures {
namespace {

using layers::Kind;
using layers::Layer;

// Layers of the same frame share what takes long to work out.
struct Shared {
    struct Scene {
        bool has[2] = {}, hasCut[2] = {};
        cutout::Shades coverage[2];
        cutout::Straight cut[2];
    };
    unsigned long long frame = 0;
    std::vector<Scene> scenes;

    Scene &Of(const Layer &layer, const passes::Frame &f) {
        if (std::exchange(frame, f.number) != f.number || scenes.size() < f.scenes.size()) {
            scenes.resize(f.scenes.size());
            for (Scene &scene : scenes)
                for (bool *known : {&scene.has[0], &scene.has[1], &scene.hasCut[0], &scene.hasCut[1]}) *known = false;
        }
        return scenes[size_t(&f.Of(layer.look) - f.scenes.data())];
    }
    const cutout::Shades &Coverage(const Layer &layer, const passes::Frame &f) {
        Scene &scene = Of(layer, f);
        cutout::Shades &coverage = scene.coverage[layer.weapon];
        if (!std::exchange(scene.has[layer.weapon], true)) coverage = cutout::Coverage(f.Of(layer.look).figures, layer.weapon);
        return coverage;
    }
    const cutout::Straight &Cut(const Layer &layer, const passes::Frame &f) {
        const cutout::Shades &covers = Coverage(layer, f);
        Scene &scene = Of(layer, f);
        cutout::Straight &cut = scene.cut[layer.weapon];
        const passes::Pictures &own = f.Of(layer.look);
        if (!std::exchange(scene.hasCut[layer.weapon], true))
            cut = cutout::CutPlayers(covers, layer.weapon ? own.clean : own.withoutWeapon, f.Of(layers::WorldLookOf(layer)).world);
        return cut;
    }
} g_shared;

cutout::Straight Transparent(const Layer &layer, const passes::Frame &f) {
    return layer.kind == Kind::Hud ? cutout::CutHud(f.Of(layer.look).hud) : g_shared.Cut(layer, f);
}

cutout::Distances DistancesOf(const Layer &layer, const passes::Frame &f) {
    const passes::Pictures &p = f.Of(layer.look);
    const auto &depth = layer.kind == Kind::WorldDepth ? p.worldDepth : layer.weapon ? p.depth : p.depthWithoutWeapon;
    cutout::Distances distances = cutout::ToDistances(depth, f.nearest, f.farthest);
    if (layer.kind == Kind::PlayersDepth) cutout::KeepPlayers(distances, p.figures, layer.weapon, f.farthest);
    return distances;
}

cutout::Bgra Gray(const cutout::Shades &shades) {
    cutout::Bgra picture(shades.size() * 4, 255);
    for (size_t i = 0; i < shades.size(); i++) memset(&picture[i * 4], (shades[i] + 128) / 257, 3);
    return picture;
}

// Without transparency.
cutout::Bgra Opaque(const Layer &layer, const passes::Frame &f) {
    const passes::Pictures &p = f.Of(layer.look);
    switch (layer.kind) {
    case Kind::Clean: return layer.weapon ? layer.hud ? p.usual : p.clean : layer.hud ? p.withoutWeaponHud : p.withoutWeapon;
    case Kind::World: return layer.hud ? p.worldHud : p.world;
    case Kind::Mask: return Gray(g_shared.Coverage(layer, f));
    case Kind::Hud:
        if (layer.background == layers::Background::Black) return p.hud.black;
        if (layer.background == layers::Background::White) return p.hud.white;
        [[fallthrough]];
    case Kind::Players: return cutout::PutOver(Transparent(layer, f), layer.background);
    default: return Gray(cutout::ToShades(DistancesOf(layer, f), layer));
    }
}

void PutOverChecks(cutout::Bgra &into, const cutout::Straight &picture, int width) {
    constexpr size_t kSquare = 16;
    into.resize(picture.size());
    for (size_t i = 0; i < picture.size() / 4; i++) {
        const bool light = ((i % size_t(width)) / kSquare + i / size_t(width) / kSquare) % 2;
        const uint32_t behind = light ? 110 : 80, share = picture[i * 4 + 3];
        for (size_t c = 0; c < 3; c++) into[i * 4 + c] = uint8_t((picture[i * 4 + 2 - c] / 257 * share + behind * (65535 - share)) / 65535);
        into[i * 4 + 3] = 255;
    }
}

template <typename T> encoder::Picture Keep(std::vector<T> made) {
    const auto kept = std::make_shared<std::vector<T>>(std::move(made));
    return {{kept, kept->data()}, kept->size() * sizeof(T)};
}

} // namespace

encoder::Preset PresetOf(const Layer &layer, encoder::Preset recording) {
    if (layers::IsTransparent(layer)) return encoder::Preset::Transparent;
    if (layers::IsDepth(layer.kind)) return layer.exr ? encoder::Preset::Exr : encoder::Preset::Gray;
    return recording;
}

encoder::Picture ForFile(const Layer &layer, const passes::Frame &frame) {
    if (layers::IsTransparent(layer)) {
        cutout::Straight picture = Transparent(layer, frame);
        if (layer.premultiplied) cutout::Premultiply(picture);
        return Keep(std::move(picture));
    }
    if (!layers::IsDepth(layer.kind)) return Keep(Opaque(layer, frame));
    if (layer.exr) return Keep(DistancesOf(layer, frame));
    cutout::Shades shades = cutout::ToShades(DistancesOf(layer, frame), layer);
    cutout::ToVideoLevels(shades);
    return Keep(std::move(shades));
}

const cutout::Bgra &ForWindow(const layers::List &list, const passes::Frame &frame) {
    static cutout::Bgra shown;
    size_t columns = 1;
    while (columns * columns < list.size()) columns++;
    const size_t width = size_t(frame.width), height = size_t(frame.height);
    cutout::Bgra all(columns > 1 ? width * height * 4 : 0), one;
    for (size_t place = 0; place < list.size(); place++) {
        if (layers::IsTransparent(list[place])) PutOverChecks(one, Transparent(list[place], frame), frame.width);
        else one = Opaque(list[place], frame);
        if (columns == 1) break;
        const size_t w = width / columns, h = height / columns, left = place % columns * w, top = place / columns * h;
        for (size_t y = 0; y < h; y++) // the bottom row comes first
            for (size_t x = 0; x < w; x++)
                memcpy(&all[((height - 1 - top - y) * width + left + x) * 4], &one[((height - 1 - y * columns) * width + x * columns) * 4], 4);
    }
    shown = std::move(columns > 1 ? all : one);
    return shown;
}

} // namespace layerpictures
