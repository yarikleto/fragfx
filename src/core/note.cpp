#include "note.h"
#include "../platform/locked_file.h"
#include <cstdlib>

namespace {
platform::LockedFile g_note;
}

namespace note {

void Write(const Files &files) {
    const char *folder = getenv("AFX_RECORDINGS");
    if (!folder || !*folder) return;
    std::string text;
    if (!files.video.empty()) text += "video " + files.video + "\n";
    text += "picture " + files.picture + "\nmuxed " + files.muxed + "\n";
    for (auto &other : files.others) text += "other " + other + "\n";
    Remove();
    platform::Create(g_note, folder, "recording-", text);
}

void Remove() { platform::Remove(g_note); }

} // namespace note
