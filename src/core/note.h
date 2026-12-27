// Tells FragFX outside the game which files a recording creates, so that it can clean up if the game crashes.
// The other side is crates/fragfx-core/src/leftovers.rs.
#pragma once
#include <string>
#include <vector>

namespace note {

struct Picture {
    std::string video;   // the finished recording; empty if an unfinished one is of no use
    std::string picture; // what ffmpeg writes while recording: a file, or a folder with a file for each frame
    std::string muxed;
};
struct Files {
    std::vector<Picture> pictures; // the usual video, then its layers
    std::vector<std::string> others;
};

void Write(const Files &files); // into $AFX_RECORDINGS; without it, nothing happens
void Remove();

} // namespace note
