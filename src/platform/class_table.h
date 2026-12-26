// Finds functions of the game's own classes, which no interface leads to.
#pragma once

namespace platform {
// The table of virtual functions of a class in a loaded file, or nullptr. `name` is the class as the compiler writes
// it, like "3Dog". A class with several bases has a table for each; `offset` says where in the object its base begins.
void **FindClassTable(const char *file, const char *name, long offset);
bool InSameFile(const void *a, const void *b);
} // namespace platform
