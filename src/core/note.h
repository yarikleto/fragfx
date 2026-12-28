#pragma once
#include <string>
#include <vector>

namespace note {

struct Picture {
    std::string video;
    std::string picture;
    std::string muxed;
};
struct Files {
    std::vector<Picture> pictures;
    std::vector<std::string> others;
};

void Write(const Files &files);
void Remove();

}
