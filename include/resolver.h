#ifndef RESOLVER_H
#define RESOLVER_H

#define MAX_PATH 1024

struct mini_unionfs_state {
    char lowerdir[MAX_PATH];
    char upperdir[MAX_PATH];
};

extern struct mini_unionfs_state fs_state;

int resolve_path(const char *path, char *resolved);

#endif
