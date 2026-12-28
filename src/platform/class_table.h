#pragma once

namespace platform {
void **FindClassTable(const char *file, const char *name, long offset);
bool InSameFile(const void *a, const void *b);
const char *ClassName(const void *object);
bool CanBeObject(const void *value);
void *WholeObject(const char *file, void *part);
bool ReplaceEntry(void **entry, void *replacement, void **original);
template <typename F> bool Replace(void **entry, F replacement, F &original) {
    return ReplaceEntry(entry, reinterpret_cast<void *>(replacement), reinterpret_cast<void **>(&original));
}
}
