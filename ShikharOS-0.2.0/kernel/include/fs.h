#pragma once
#include "os.h"
#define PATH_CAP 128
struct file {
    char path[PATH_CAP];
    bool dir;
    const char *text;
    uint64_t frame;
};
const struct file *find_file(const char *path);
const struct file *fs_index(unsigned n);
bool child_of(const char *parent, const char *path);
bool resolve(const char *cwd, const char *src, char out[PATH_CAP]);
const char *fs_create(const char *path, bool dir, const char *text, bool append);
const char *fs_unlink(const char *path, const char *cwd);
#define HOME_ROOT "/home/guest"
#define HOME_LIMIT 64u
bool is_home(const char *path);
const char *home_changed(void);
