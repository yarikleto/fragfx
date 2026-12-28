#pragma once
#include <string>

namespace platform {
struct LockedFile {
    int fd = -1;
    std::string path;
};
bool Create(LockedFile &file, const std::string &folder, const std::string &name, const std::string &text);
void Remove(LockedFile &file);
}
