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
    for (const Picture &p : files.pictures) {
        if (!p.video.empty()) text += "video " + p.video + "\n";
        text += "picture " + p.picture + "\nmuxed " + p.muxed + "\n";
    }
    for (auto &other : files.others) text += "other " + other + "\n";
    Remove();
    platform::Create(g_note, folder, "recording-", text);
}

void Remove() { platform::Remove(g_note); }

} // namespace note
