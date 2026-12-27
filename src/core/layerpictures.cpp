#include "layerpictures.h"
#include <cstring>

namespace layerpictures {
namespace {

using layers::Kind;
using layers::Layer;

// Layers of the same frame share what takes long to work out.
struct Shared {
    unsigned long long frame = 0;
    bool has[2] = {}, hasCut[2] = {};
    cutout::Shades coverage[2];
    cutout::Straight cut[2];

    void Begin(const passes::Frame &f) {
        if (frame == f.number) return;
        frame = f.number;
        for (bool *known : {&has[0], &has[1], &hasCut[0], &hasCut[1]}) *known = false;
    }
    const cutout::Shades &Coverage(const passes::Frame &f, bool weapon) {
        Begin(f);
        if (!has[weapon]) coverage[weapon] = cutout::Coverage(f.figures, weapon), has[weapon] = true;
        return coverage[weapon];
    }
    const cutout::Straight &Cut(const passes::Frame &f, bool weapon) {
        const cutout::Shades &covers = Coverage(f, weapon);
        if (!hasCut[weapon]) cut[weapon] = cutout::CutPlayers(covers, weapon ? f.clean : f.withoutWeapon, f.world), hasCut[weapon] = true;
        return cut[weapon];
    }
} g_shared;

cutout::Straight Transparent(const Layer &layer, const passes::Frame &f) {
    return layer.kind == Kind::Hud ? cutout::CutHud(f.hud) : g_shared.Cut(f, layer.weapon);
}

cutout::Distances DistancesOf(const Layer &layer, const passes::Frame &f) {
    const auto &depth = layer.kind == Kind::WorldDepth ? f.worldDepth : layer.weapon ? f.depth : f.depthWithoutWeapon;
    cutout::Distances distances = cutout::ToDistances(depth, f.nearest, f.farthest);
    if (layer.kind == Kind::PlayersDepth) cutout::KeepPlayers(distances, f.figures, layer.weapon, f.farthest);
    return distances;
}

cutout::Bgra Gray(const cutout::Shades &shades) {
    cutout::Bgra picture(shades.size() * 4, 255);
    for (size_t i = 0; i < shades.size(); i++) memset(&picture[i * 4], (shades[i] + 128) / 257, 3);
    return picture;
}

// Without transparency.
cutout::Bgra Opaque(const Layer &layer, const passes::Frame &f) {
    switch (layer.kind) {
    case Kind::Clean: return layer.weapon ? layer.hud ? f.usual : f.clean : layer.hud ? f.withoutWeaponHud : f.withoutWeapon;
    case Kind::World: return layer.hud ? f.worldHud : f.world;
    case Kind::Mask: return Gray(g_shared.Coverage(f, layer.weapon));
    case Kind::Hud:
        if (layer.background == layers::Background::Black) return f.hud.black;
        if (layer.background == layers::Background::White) return f.hud.white;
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
