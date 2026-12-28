#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
    (void)argc;
    char script[4096];
    snprintf(script, sizeof script, "%s.sh", argv[0]);
    unsetenv("DYLD_INSERT_LIBRARIES");
    unsetenv("DYLD_LIBRARY_PATH");
    argv[0] = script;
    execv(script, argv);
    perror(script);
    return 1;
}
