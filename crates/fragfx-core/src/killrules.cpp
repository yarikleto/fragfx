// Lets killrules.rs use the kill feed rules of the game library.
#include "killrules.h"
#include "text.h"

// Calls `add` with every option of a rule or a made-up kill, or `fail` with the problem.
extern "C" void fragfx_read_kill(const char *words, size_t size, bool fake, void *context,
                                 void (*add)(void *context, const char *name, size_t nameSize, const char *value, size_t valueSize),
                                 void (*fail)(void *context, const char *problem, size_t size)) {
    killrules::Options options;
    std::string error;
    if (!(fake ? killrules::ReadFake : killrules::ReadRule)(std::string(words, size), options, error))
        return fail(context, error.data(), error.size());
    for (const auto &[name, value] : options) add(context, name.data(), name.size(), value.data(), value.size());
}

extern "C" bool fragfx_is_sound_name(const char *text, size_t size) { return text::IsSoundName(std::string(text, size)); }
