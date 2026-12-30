#include "fs.h"
#define DIR(p) {p, true, NULL, NO_FRAME}
#define FILE_RO(p, s) {p, false, s, NO_FRAME}
/* A directory entry with an empty name is unused. The immutable base and
   scratch entries share the same lookup path. */
static struct file nodes[96] = {
    DIR("/"),
    DIR("/boot"),
    DIR("/etc"),
    DIR("/usr"),
    DIR("/usr/bin"),
    DIR("/usr/share"),
    DIR("/usr/share/doc"),
    DIR("/dev"),
    DIR("/proc"),
    DIR("/var"),
    DIR("/var/log"),
    DIR("/home"),
    DIR("/home/guest"),
    DIR("/tmp"),
#ifdef __x86_64__
    FILE_RO("/usr/bin/hello", NULL),
    FILE_RO("/usr/bin/counter", NULL),
    FILE_RO("/usr/bin/fault-demo", NULL),
    FILE_RO("/usr/bin/compute", NULL),
#endif
    FILE_RO("/hello.txt", "Hello from ShikharOS!\n"),
    FILE_RO("/etc/os-release", "NAME=ShikharOS\nID=shikharos\nVERSION_ID=" VERSION
                               "\nPRETTY_NAME=\"ShikharOS " VERSION "\"\n"),
    FILE_RO("/etc/hostname", "shikhar\n"),
    FILE_RO("/proc/version", "ShikharOS " VERSION " " ARCH_NAME " (freestanding C17)\n"),
    FILE_RO("/proc/cpuinfo", "architecture: " ARCH_NAME "\nactive CPUs: 1\n"),
    FILE_RO("/proc/meminfo", NULL),
    FILE_RO("/var/log/boot.log", NULL),
    FILE_RO("/usr/share/doc/start.txt",
            "Type disk to check home storage. /tmp clears on every boot.\n"
            "Try: cd /home/guest\n"
            "     mkdir notes\n"
            "     echo Hello > notes/demo\n"
            "     cat notes/demo\n"
            "     mem\n"
#ifdef __x86_64__
            "     run demo\n"
#endif
            "Only built-in commands and bundled demos are supported.\n")};
static bool prefix(const char *s, const char *p) {
    while (*p)
        if (*s++ != *p++)
            return false;
    return true;
}
bool child_of(const char *parent, const char *path) {
    if (!prefix(path, parent))
        return false;
    const char *tail = path + length(parent);
    if (!equal(parent, "/") && *tail++ != '/')
        return false;
    if (!*tail)
        return false;
    while (*tail)
        if (*tail++ == '/')
            return false;
    return true;
}
const struct file *fs_index(unsigned n) {
    return n < ARRAY_LEN(nodes) ? &nodes[n] : NULL;
}
static struct file *lookup(const char *path) {
    for (unsigned i = 0; i < ARRAY_LEN(nodes); i++)
        if (nodes[i].path[0] && equal(nodes[i].path, path))
            return &nodes[i];
    return NULL;
}
const struct file *find_file(const char *p) {
    return lookup(p);
}
static void parent_of(char *out) {
    size_t k = length(out);
    while (k > 1 && out[k - 1] != '/')
        --k;
    out[k > 1 ? k - 1 : 1] = 0;
}
bool resolve(const char *cwd, const char *src, char out[PATH_CAP]) {
    if (!*src || !copy_str(out, PATH_CAP, *src == '/' ? "/" : cwd))
        return false;
    while (*src) {
        while (*src == '/')
            src++;
        if (!*src)
            break;
        const char *start = src;
        while (*src && *src != '/')
            src++;
        size_t n = (size_t)(src - start);
        if (n == 1 && start[0] == '.')
            continue;
        if (n == 2 && start[0] == '.' && start[1] == '.') {
            parent_of(out);
            continue;
        }
        size_t k = length(out);
        if (k + n + (k > 1) >= PATH_CAP)
            return false;
        if (k > 1)
            out[k++] = '/';
        memcpy(out + k, start, n);
        out[k + n] = 0;
        if (*src) {
            const struct file *parent = lookup(out);
            if (!parent || !parent->dir)
                return false;
        }
    }
    return true;
}
/* Mutation functions receive canonical absolute paths from resolve(). */
bool is_home(const char *path) {
    return prefix(path, HOME_ROOT "/");
}
static bool writable(const char *path) {
    return prefix(path, "/home/guest/") || prefix(path, "/tmp/");
}
const char *fs_create(const char *path, bool dir, const char *text, bool append) {
    if (!writable(path))
        return "Read-only path";
    char parent[PATH_CAP];
    if (!copy_str(parent, PATH_CAP, path))
        return "Path too long";
    parent_of(parent);
    const struct file *d = lookup(parent);
    if (!d || !d->dir)
        return "Parent directory not found";
    struct file *f = lookup(path);
    if (f && (f->dir || dir))
        return "Entry already exists";
    if (f && !text)
        return NULL;
    size_t offset = (f && append) ? length(f->text) : 0;
    if (text && length(text) >= PAGE_SIZE - offset)
        return "File too large";
    if (!f) {
        if (is_home(path)) {
            unsigned count = 0;
            for (unsigned i = 0; i < ARRAY_LEN(nodes); i++)
                if (is_home(nodes[i].path))
                    count++;
            if (count >= HOME_LIMIT)
                return "Home directory full";
        }
        for (unsigned i = 0; i < ARRAY_LEN(nodes); i++)
            if (!nodes[i].path[0]) {
                f = &nodes[i];
                break;
            }
        if (!f)
            return "File table full";
        uint64_t p = dir ? NO_FRAME : frame_take();
        if (!dir && p == NO_FRAME)
            return "Out of memory";
        copy_str(f->path, PATH_CAP, path);
        f->dir = dir;
        f->frame = p;
        if (!dir) {
            char *buf = (char *)(direct_map + p);
            memset(buf, 0, PAGE_SIZE);
            f->text = buf;
        }
    }
    if (!dir && text)
        copy_str((char *)(direct_map + f->frame) + offset, PAGE_SIZE - offset, text);
    return is_home(path) ? home_changed() : NULL;
}
const char *fs_unlink(const char *path, const char *cwd) {
    struct file *f = lookup(path);
    if (!f)
        return "File not found";
    if (!writable(path))
        return "Read-only path";
    if (equal(path, cwd))
        return "Directory in use";
    if (f->dir) {
        for (unsigned i = 0; i < ARRAY_LEN(nodes); i++)
            if (child_of(path, nodes[i].path))
                return "Directory not empty";
    } else {
        memset((void *)(direct_map + f->frame), 0, PAGE_SIZE);
        if (!frame_return(f->frame))
            return "Allocation error";
    }
    bool home = is_home(f->path);
    memset(f, 0, sizeof *f);
    return home ? home_changed() : NULL;
}
