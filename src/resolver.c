#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "resolver.h"

struct mini_unionfs_state fs_state;

int is_whiteout(const char *path) {
    char whiteout[MAX_PATH];

    int ret = snprintf(whiteout, MAX_PATH, "%s/.wh.%s",
                       fs_state.upperdir, path + 1);

    // check if truncated
    if (ret >= MAX_PATH) {
        printf("Path too long!\n");
        return 0;
    }

    return access(whiteout, F_OK) == 0;
}

int resolve_path(const char *path, char *resolved) {
    
    if (strcmp(path, "/") == 0) {
    strcpy(resolved, fs_state.upperdir);
    return 0;
    }
    
    if (path == NULL || resolved == NULL)
    return -1;

    char upper[MAX_PATH];
    char lower[MAX_PATH];

    snprintf(upper, MAX_PATH, "%s%s", fs_state.upperdir, path);
    snprintf(lower, MAX_PATH, "%s%s", fs_state.lowerdir, path);

    // 1. Check whiteout
    if (is_whiteout(path)) {
        return -1;  // hidden
    }

    // 2. Check upper
    if (access(upper, F_OK) == 0) {
        strcpy(resolved, upper);
        return 0;
    }

    // 3. Check lower
    if (access(lower, F_OK) == 0) {
        strcpy(resolved, lower);
        return 0;
    }

    return -1;
}
