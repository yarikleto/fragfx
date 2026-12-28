#include "effects.h"
#include "layers.h"
#include <sstream>

static layers::List ReadAll(const char *lines, size_t size, size_t &wrong, std::string &error) {
    layers::List list;
    std::istringstream in(std::string(lines, size));
    size_t number = 1;
    for (std::string line; std::getline(in, line); number++)
        if (!layers::Read(list, line, error)) return wrong = number, layers::List{};
    return list;
}

extern "C" void fragfx_read_layers(const char *lines, size_t size, void *context,
                                   void (*fail)(void *context, size_t line, const char *problem, size_t size)) {
    std::string error;
    size_t wrong = 0;
    ReadAll(lines, size, wrong, error);
    if (wrong) fail(context, wrong, error.data(), error.size());
}

extern "C" int fragfx_count_drawings(const char *lines, size_t size) {
    std::string error;
    size_t wrong = 0;
    return layers::Drawings(ReadAll(lines, size, wrong, error));
}

extern "C" void fragfx_layer_kinds(void *context, void (*add)(void *context, const char *kind, const char *setting, const char *value)) {
    for (size_t kind = 0; kind < layers::KindNames().size(); kind++) {
        layers::Layer usual{};
        usual.kind = layers::Kind(kind);
        for (const std::string &setting : layers::SettingsOf(usual.kind))
            add(context, layers::KindName(usual.kind), setting.c_str(), layers::Value(usual, setting).c_str());
    }
}

extern "C" void fragfx_check_effects(const char *lines, size_t size, int width, int height, void *context,
                                     void (*tell)(void *context, size_t layer, int isMissing, const char *problem, size_t size)) {
    std::string error;
    size_t wrong = 0, number = 0;
    for (const layers::Layer &layer : ReadAll(lines, size, wrong, error)) {
        number++;
        if (layer.effects.IsOff()) continue;
        effects::Loaded loaded;
        if (!effects::Load(layer.effects, {}, {width, height}, loaded, error)) tell(context, number, 1, error.data(), error.size());
        for (const std::string &problem : effects::Problems(loaded)) tell(context, number, 0, problem.data(), problem.size());
    }
}
