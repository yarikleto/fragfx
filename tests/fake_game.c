// Stands in for the game in tests: a program of the same kind, so that the library is really loaded into it.
// Then it runs the script next to it, which has the same name with .sh at the end.
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
    (void)argc;
    char script[4096];
    snprintf(script, sizeof script, "%s.sh", argv[0]);
    unsetenv("DYLD_INSERT_LIBRARIES"); // bash is another kind of program
    unsetenv("DYLD_LIBRARY_PATH");
    argv[0] = script;
    execv(script, argv);
    perror(script);
    return 1;
}
