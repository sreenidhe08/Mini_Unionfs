#include <stdio.h>
#include <string.h>
#include "resolver.h"

int main(int argc, char *argv[]) {

    if (argc < 3) {
        printf("Usage: %s <lowerdir> <upperdir>\n", argv[0]);
        return 1;
    }

    strcpy(fs_state.lowerdir, argv[1]);
    strcpy(fs_state.upperdir, argv[2]);

    printf("Lower: %s\nUpper: %s\n", fs_state.lowerdir, fs_state.upperdir);

    // 🔽 ADD THIS TEST BLOCK
    char resolved[1024];

    if (resolve_path("/a.txt", resolved) == 0)
        printf("a.txt → %s\n", resolved);
    else
        printf("a.txt not found\n");

    if (resolve_path("/b.txt", resolved) == 0)
        printf("b.txt → %s\n", resolved);
    else
        printf("b.txt not found\n");

    if (resolve_path("/c.txt", resolved) == 0)
        printf("c.txt → %s\n", resolved);
    else
        printf("c.txt not found\n");

    return 0;
}
