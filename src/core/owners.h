// Which player the things belong to that the game draws, and which model they have.
#pragma once

namespace owners {

struct Owner {
    int player = 0; // the place in the match, from 1; 0: nobody
    int team = 0;   // as looks::Team
    const char *model = "";
};

// Main thread only.
bool Hook();                         // False if this game version does not allow it.
void Learn();                        // before the passes of a frame, because things come and go
void NameEverything(bool on);        // the game draws players in a fast way that does not say who it is
Owner Of(void *drawn, void *wanted); // the thing that is drawn, or else the object that wants the material

} // namespace owners
