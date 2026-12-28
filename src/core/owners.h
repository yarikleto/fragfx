#pragma once

namespace owners {

struct Owner {
    int player = 0;
    int team = 0;
    const char *model = "";
};

bool Hook();
void Learn();
void NameEverything(bool on);
Owner Of(void *drawn, void *wanted);

}
