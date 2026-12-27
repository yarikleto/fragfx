// Lets campath.rs use the files of the game library.
#include "campath.h"
#include "pathfile.h"

using Done = void (*)(void *context, bool ok, const char *text, size_t size);

namespace {
void Tell(void *context, Done done, bool ok, const std::string &text) { done(context, ok, text.data(), text.size()); }
constexpr const char *kNoClock = "open its demo in the game first; without it the times in a file of HLAE have no meaning";
} // namespace

// These read a path or views in any form and call `done` with them in our JSON, or as XML of HLAE if `xml` is set, or
// with the problem. `rate` is 0 while no demo is running.
extern "C" void fragfx_convert_path(const char *text, size_t size, size_t least, double zero, double rate, bool xml, void *context, Done done) {
    const std::string in(text, size);
    const pathfile::Clock clock{zero, rate};
    const bool isXml = pathfile::IsXml(in);
    if ((isXml || xml) && !(rate > 0)) return Tell(context, done, false, kNoClock);
    campath::Path path;
    std::string error;
    const bool ok = isXml ? pathfile::FromXml(in, clock, path, error) : pathfile::FromJson(in, path, error, least);
    Tell(context, done, ok, !ok ? error : xml ? pathfile::ToXml(path, clock) : pathfile::ToJson(path));
}

extern "C" void fragfx_convert_views(const char *text, size_t size, bool xml, void *context, Done done) {
    const std::string in(text, size);
    pathfile::Views views;
    std::string error;
    const bool ok = pathfile::IsXml(in) ? pathfile::FromXml(in, views, error) : pathfile::FromJson(in, views, error);
    Tell(context, done, ok, !ok ? error : xml ? pathfile::ToXml(views) : pathfile::ToJson(views));
}

extern "C" bool fragfx_is_xml(const char *text, size_t size) { return pathfile::IsXml(std::string(text, size)); }
