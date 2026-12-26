// Tells FragFX outside the game which files a recording creates, so that it can clean up if the game crashes.
// The other side is crates/fragfx-core/src/leftovers.rs.
#pragma once
#include <string>
#include <vector>

namespace note {

struct Files {
    std::string video;   // the finished recording; empty if an unfinished one is of no use
    std::string picture; // what ffmpeg writes while recording
    std::string muxed;
    std::vector<std::string> others;
};

void Write(const Files &files); // into $AFX_RECORDINGS; without it, nothing happens
void Remove();

} // namespace note
