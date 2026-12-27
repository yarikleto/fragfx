// Lets layers.rs use the rules for layers of the game library.
#include "layers.h"
#include <sstream>

// Reads one layer from each line, or tells the number of the first line that is wrong.
static layers::List ReadAll(const char *lines, size_t size, size_t &wrong, std::string &error) {
    layers::List list;
    std::istringstream in(std::string(lines, size));
    size_t number = 1;
    for (std::string line; std::getline(in, line); number++)
        if (!layers::Read(list, line, error)) return wrong = number, layers::List{};
    return list;
}

// Calls `add` with every layer, or `fail` with the first problem.
extern "C" void fragfx_read_layers(const char *lines, size_t size, const char *video, size_t videoSize, void *context,
                                   void (*add)(void *context, const char *name, size_t nameSize, const char *file, size_t fileSize),
                                   void (*fail)(void *context, size_t line, const char *problem, size_t size)) {
    std::string error;
    size_t wrong = 0;
    const layers::List list = ReadAll(lines, size, wrong, error);
    if (wrong) return fail(context, wrong, error.data(), error.size());
    for (const layers::Layer &layer : list) {
        const std::string file = layer.record ? layers::FileOf(layer, std::string(video, videoSize)) : "";
        add(context, layer.name.data(), layer.name.size(), file.data(), file.size());
    }
}

// How many times the game draws each picture while it records these layers.
extern "C" int fragfx_count_drawings(const char *lines, size_t size) {
    std::string error;
    size_t wrong = 0;
    return layers::Drawings(ReadAll(lines, size, wrong, error));
}

// Calls `add` with every setting of every kind, and its usual value.
extern "C" void fragfx_layer_kinds(void *context, void (*add)(void *context, const char *kind, const char *setting, const char *value)) {
    for (size_t kind = 0; kind < layers::KindNames().size(); kind++) {
        layers::Layer usual{};
        usual.kind = layers::Kind(kind);
        for (const std::string &setting : layers::SettingsOf(usual.kind))
            add(context, layers::KindName(usual.kind), setting.c_str(), layers::Value(usual, setting).c_str());
    }
}
