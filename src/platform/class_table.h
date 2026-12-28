// Finds functions of the game's own classes, which no interface leads to.
#pragma once

namespace platform {
// The table of virtual functions of a class in a loaded file, or nullptr. `name` is the class as the compiler writes
// it, like "3Dog". A class with several bases has a table for each; `offset` says where in the object its base begins.
void **FindClassTable(const char *file, const char *name, long offset);
bool InSameFile(const void *a, const void *b);
// The class of an object as the compiler writes it, or "" if it has none. The object must begin with a table of functions.
const char *ClassName(const void *object);
// False for numbers that the game passes on where another caller has an object.
bool CanBeObject(const void *value);
// The object that `part`, one of its bases, belongs to. nullptr if it cannot be an object, or its class is not from this file.
void *WholeObject(const char *file, void *part);
// Puts another function into a table of virtual functions. False if the table is not what it should be.
bool ReplaceEntry(void **entry, void *replacement, void **original);
template <typename F> bool Replace(void **entry, F replacement, F &original) {
    return ReplaceEntry(entry, reinterpret_cast<void *>(replacement), reinterpret_cast<void **>(&original));
}
} // namespace platform
