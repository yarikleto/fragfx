#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace platform {

struct PictureFile {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
};
bool Read(const std::string &path, PictureFile &picture);

}
