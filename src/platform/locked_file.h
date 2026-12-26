#pragma once
#include <string>

namespace platform {
struct LockedFile {
    int fd = -1;
    std::string path;
};
// The file is locked until it is removed or the process ends, in whatever way. It appears in the folder complete and
// locked, with a new name that begins with `name`.
bool Create(LockedFile &file, const std::string &folder, const std::string &name, const std::string &text);
void Remove(LockedFile &file);
} // namespace platform
