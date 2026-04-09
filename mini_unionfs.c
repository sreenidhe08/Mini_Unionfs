#define FUSE_USE_VERSION 31

#include <fuse3/fuse.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <stdlib.h>
#include <limits.h> // Required for PATH_MAX

struct mini_unionfs_state {
    char *lower_dir;
    char *upper_dir;
};

#define UNIONFS_DATA ((struct mini_unionfs_state *) fuse_get_context()->private_data)

// 🔹 Updated Helper: Use PATH_MAX to avoid truncation
void build_path(char *dest, const char *base, const char *path) {
    // Use PATH_MAX instead of 512
    snprintf(dest, PATH_MAX, "%s%s", base, path);
}

int file_exists(const char *path) {
    struct stat st;
    return (lstat(path, &st) == 0);
}

int resolve_path(const char *path, char *resolved) {
    char upper_path[PATH_MAX], lower_path[PATH_MAX], whiteout[PATH_MAX], dir[PATH_MAX];

    build_path(upper_path, UNIONFS_DATA->upper_dir, path);
    build_path(lower_path, UNIONFS_DATA->lower_dir, path);

    char *filename = strrchr(path, '/');
    if (filename) {
        size_t len = filename - path;
        strncpy(dir, path, len);
        dir[len] = '\0';
        filename++;
    } else {
        strcpy(dir, "");
        filename = (char *)path;
    }

    snprintf(whiteout, PATH_MAX, "%s%s/.wh.%s", 
             UNIONFS_DATA->upper_dir, dir, filename);

    if (file_exists(whiteout)) return -ENOENT;
    if (file_exists(upper_path)) {
        strcpy(resolved, upper_path);
        return 0;
    }
    if (file_exists(lower_path)) {
        strcpy(resolved, lower_path);
        return 0;
    }

    return -ENOENT;
}

int copy_to_upper(const char *path) {
    char lower[PATH_MAX], upper[PATH_MAX];
    build_path(lower, UNIONFS_DATA->lower_dir, path);
    build_path(upper, UNIONFS_DATA->upper_dir, path);

    FILE *src = fopen(lower, "r");
    if (!src) return -errno;

    FILE *dst = fopen(upper, "w");
    if (!dst) {
        fclose(src);
        return -errno;
    }

    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
        fwrite(buf, 1, n, dst);
    }

    fclose(src);
    fclose(dst);
    return 0;
}

static int unionfs_getattr(const char *path, struct stat *stbuf, struct fuse_file_info *fi) {
    (void) fi;
    char resolved[PATH_MAX];
    int res = resolve_path(path, resolved);
    if (res != 0) return res;
    if (lstat(resolved, stbuf) == -1) return -errno;
    return 0;
}

static int unionfs_readdir(const char *path, void *buf, fuse_fill_dir_t filler, 
                           off_t offset, struct fuse_file_info *fi, enum fuse_readdir_flags flags) {
    (void) offset; (void) fi; (void) flags;
    DIR *dp;
    struct dirent *de;
    char upper_path[PATH_MAX], lower_path[PATH_MAX];

    build_path(upper_path, UNIONFS_DATA->upper_dir, path);
    build_path(lower_path, UNIONFS_DATA->lower_dir, path);

    filler(buf, ".", NULL, 0, 0);
    filler(buf, "..", NULL, 0, 0);

    dp = opendir(upper_path);
    if (dp) {
        while ((de = readdir(dp)) != NULL) {
            if (strncmp(de->d_name, ".wh.", 4) == 0) continue;
            filler(buf, de->d_name, NULL, 0, 0);
        }
        closedir(dp);
    }

    dp = opendir(lower_path);
    if (dp) {
        while ((de = readdir(dp)) != NULL) {
            char whiteout[PATH_MAX];
            snprintf(whiteout, PATH_MAX, "%s%s/.wh.%s", 
                     UNIONFS_DATA->upper_dir, path, de->d_name);
            if (file_exists(whiteout)) continue;
            filler(buf, de->d_name, NULL, 0, 0);
        }
        closedir(dp);
    }
    return 0;
}

static int unionfs_open(const char *path, struct fuse_file_info *fi) {
    char resolved[PATH_MAX];
    int res = resolve_path(path, resolved);
    if (res != 0) return res;

    if ((fi->flags & O_WRONLY) || (fi->flags & O_RDWR)) {
        char upper[PATH_MAX];
        build_path(upper, UNIONFS_DATA->upper_dir, path);
        if (!file_exists(upper)) {
            int ret = copy_to_upper(path);
            if (ret != 0) return ret;
            strcpy(resolved, upper);
        }
    }

    int fd = open(resolved, fi->flags);
    if (fd == -1) return -errno;
    close(fd);
    return 0;
}

static int unionfs_read(const char *path, char *buf, size_t size, off_t offset, struct fuse_file_info *fi) {
    (void) fi;
    char resolved[PATH_MAX];
    int res = resolve_path(path, resolved);
    if (res != 0) return res;

    int fd = open(resolved, O_RDONLY);
    if (fd == -1) return -errno;
    int ret = pread(fd, buf, size, offset);
    if (ret == -1) ret = -errno;
    close(fd);
    return ret;
}

static int unionfs_write(const char *path, const char *buf, size_t size, off_t offset, struct fuse_file_info *fi) {
    (void) fi;
    char upper[PATH_MAX];
    build_path(upper, UNIONFS_DATA->upper_dir, path);
    int fd = open(upper, O_WRONLY);
    if (fd == -1) return -errno;
    int ret = pwrite(fd, buf, size, offset);
    if (ret == -1) ret = -errno;
    close(fd);
    return ret;
}

static int unionfs_unlink(const char *path) {
    char upper[PATH_MAX], lower[PATH_MAX], whiteout[PATH_MAX], dir[PATH_MAX];
    build_path(upper, UNIONFS_DATA->upper_dir, path);
    build_path(lower, UNIONFS_DATA->lower_dir, path);

    char *filename = strrchr(path, '/');
    if (filename) {
        size_t len = filename - path;
        strncpy(dir, path, len);
        dir[len] = '\0';
        filename++;
    } else {
        strcpy(dir, "");
        filename = (char *)path;
    }
    
    // Fixed: Using PATH_MAX avoids the truncation warning
    snprintf(whiteout, PATH_MAX, "%s%s/.wh.%s", 
             UNIONFS_DATA->upper_dir, dir, filename);

    if (file_exists(upper)) {
        unlink(upper);
    }
    if (file_exists(lower)) {
        FILE *f = fopen(whiteout, "w");
        if (!f) return -errno;
        fclose(f);
    }
    return 0;
}

static struct fuse_operations unionfs_oper = {
    .getattr = unionfs_getattr,
    .readdir = unionfs_readdir,
    .open    = unionfs_open,
    .read    = unionfs_read,
    .write   = unionfs_write,
    .unlink  = unionfs_unlink,
};

int main(int argc, char *argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s <lower_dir> <upper_dir> <mountpoint>\n", argv[0]);
        exit(1);
    }
    struct mini_unionfs_state *state = malloc(sizeof(struct mini_unionfs_state));
    state->lower_dir = realpath(argv[1], NULL);
    state->upper_dir = realpath(argv[2], NULL);

    char *fuse_argv[] = { argv[0], argv[3], NULL };
    return fuse_main(2, fuse_argv, &unionfs_oper, state);
}