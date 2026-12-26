// Lets campath.rs use the path rules of the game library.
#include "campath.h"

// Calls `add` with the tick and with position, angles and fov of every point. If the text is not a valid path, calls
// `fail` with the problem instead.
extern "C" void fragfx_read_path(const char *text, size_t size, size_t least, void *context,
                                 void (*add)(void *context, int tick, const double *view),
                                 void (*fail)(void *context, const char *problem, size_t size)) {
    std::vector<campath::Point> points;
    std::string error;
    if (!campath::FromJson(std::string(text, size), points, error, least)) return fail(context, error.data(), error.size());
    for (auto &p : points) {
        const campath::View &v = p.view;
        const double view[] = {v.position[0], v.position[1], v.position[2], v.angles[0], v.angles[1], v.angles[2], v.fov};
        add(context, p.tick, view);
    }
}
