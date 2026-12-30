#include "fs.h"
#include "devices.h"
/* Two self-contained snapshots. The next generation never overwrites the
 * active slot. The kernel will not initialize a disk or write sector zero. */
#define MAX_DATA (HOME_LIMIT * (4 + PATH_CAP + PAGE_SIZE))
struct header {
    char magic[8];
    uint64_t generation;
    uint32_t length, count, data_crc, header_crc;
    uint8_t padding[480];
};
_Static_assert(sizeof(struct header) == SECTOR && offsetof(struct header, header_crc) == 28,
               "disk ABI");
_Static_assert(MAX_DATA / SECTOR + 1 < 1023, "snapshot fits in one slot");
static uint8_t payload[MAX_DATA + SECTOR], verify[MAX_DATA + SECTOR];
static const char identity[SECTOR] = "SHIKHAR-DATA-v1";
static const char *status = "RAM only (no compatible data disk)";
static unsigned active;
static uint64_t generation;
static bool mounted, dirty;
static const unsigned start[2] = {1, 1024};
static uint32_t crc32(const void *data, size_t len) {
    const uint8_t *p = data;
    uint32_t c = ~0u;
    for (size_t i = 0; i < len; i++) {
        c ^= p[i];
        for (unsigned j = 0; j < 8; j++)
            c = (c >> 1) ^ ((c & 1) ? 0xedb88320u : 0u);
    }
    return ~c;
}
static bool valid_header(const struct header *h) {
    return !memcmp(h->magic, "SHKHOME1", 8) && h->generation && h->length <= MAX_DATA &&
           h->count <= HOME_LIMIT && crc32(h, 28) == h->header_crc;
}
struct entry {
    char path[PATH_CAP];
    bool dir;
    unsigned offset, size;
};
static struct entry entries[HOME_LIMIT];
static char text[PAGE_SIZE];
static bool clean_path(const char *s) {
    if (!is_home(s))
        return false;
    const char *part = s + sizeof(HOME_ROOT);
    for (const char *p = part;; p++) {
        if (*p && *p != '/') {
            if (*p < 32 || *p > 126)
                return false;
            continue;
        }
        if (p == part || (p - part == 1 && part[0] == '.') ||
            (p - part == 2 && part[0] == '.' && part[1] == '.'))
            return false;
        if (!*p)
            return true;
        part = p + 1;
    }
}
/* Validate all entries before mutating RAM. Parents must precede children.
   Reject invalid components, duplicate paths and embedded NULs. */
static bool decode(const struct header *h) {
    unsigned off = 0;
    for (unsigned i = 0; i < h->count; i++) {
        if (h->length - off < 4)
            return false;
        unsigned kind = payload[off], plen = payload[off + 1],
                 size = payload[off + 2] + 256u * payload[off + 3];
        off += 4;
        if (kind > 1 || plen <= sizeof(HOME_ROOT) || plen >= PATH_CAP || size >= PAGE_SIZE ||
            (kind && size) || plen + size > h->length - off)
            return false;
        struct entry *e = &entries[i];
        memcpy(e->path, payload + off, plen);
        e->path[plen] = 0;
        if (length(e->path) != plen || !clean_path(e->path))
            return false;
        bool parent = child_of(HOME_ROOT, e->path);
        for (unsigned j = 0; j < i; j++) {
            if (equal(e->path, entries[j].path))
                return false;
            if (entries[j].dir && child_of(entries[j].path, e->path))
                parent = true;
        }
        if (!parent)
            return false;
        off += plen;
        e->offset = off;
        e->size = size;
        e->dir = kind;
        for (unsigned j = 0; j < size; j++) {
            uint8_t c = payload[off + j];
            if (c != '\n' && (c < 32 || c > 126))
                return false;
        }
        off += size;
    }
    return off == h->length;
}
static bool restore(const struct header *h) {
    for (unsigned i = 0; i < h->count; i++) {
        struct entry *e = &entries[i];
        memcpy(text, payload + e->offset, e->size);
        text[e->size] = 0;
        if (fs_create(e->path, e->dir, e->dir ? NULL : text, false)) {
            while (i)
                fs_unlink(entries[--i].path, "/");
            return false;
        }
    }
    return true;
}
static unsigned sectors(unsigned size) {
    return (size + SECTOR - 1) / SECTOR;
}
void home_mount(void) {
    struct header h[2];
    if (!block_available())
        return;
    status = "RAM only (disk read failure)";
    if (!block_read(0, payload, 1))
        return;
    if (memcmp(identity, payload, SECTOR)) {
        status = "RAM only (unrecognized disk)";
        return;
    }
    if (!block_read(start[0], &h[0], 1) || !block_read(start[1], &h[1], 1))
        return;
    bool valid[2] = {valid_header(&h[0]), valid_header(&h[1])};
    unsigned first = valid[1] && (!valid[0] || h[1].generation > h[0].generation);
    for (unsigned i = 0; i < 2; i++) {
        unsigned slot = first ^ i;
        struct header *p = &h[slot];
        if (!valid[slot])
            continue;
        if (p->length && !block_read(start[slot] + 1, payload, sectors(p->length)))
            return;
        if (crc32(payload, p->length) != p->data_crc || !decode(p))
            continue;
        if (!restore(p)) {
            status = "RAM only (restore failed)";
            return;
        }
        generation = p->generation;
        mounted = true;
        active = slot;
        status = i || (!valid[slot ^ 1] && (generation > 1 || h[slot ^ 1].generation))
                     ? "persistent (recovered snapshot)"
                     : "persistent (virtio)";
        return;
    }
    status = "RAM only (no valid snapshot)";
}
static bool encode(struct header *h) {
    const struct file *list[HOME_LIMIT];
    unsigned n = 0, off = 0;
    for (unsigned i = 0; fs_index(i); i++) {
        const struct file *f = fs_index(i);
        if (!is_home(f->path))
            continue;
        if (n == HOME_LIMIT)
            return false;
        /* Parent paths are shorter, so this also handles reused table slots. */
        unsigned j = n++;
        while (j && length(list[j - 1]->path) > length(f->path)) {
            list[j] = list[j - 1];
            j--;
        }
        list[j] = f;
    }
    for (unsigned i = 0; i < n; i++) {
        const struct file *f = list[i];
        unsigned plen = length(f->path), size = f->dir ? 0 : length(f->text);
        if (off + 4 + plen + size > MAX_DATA)
            return false;
        payload[off++] = f->dir;
        payload[off++] = plen;
        payload[off++] = size & 255;
        payload[off++] = size >> 8;
        memcpy(payload + off, f->path, plen);
        off += plen;
        if (size)
            memcpy(payload + off, f->text, size);
        off += size;
    }
    memset(payload + off, 0, sectors(off) * SECTOR - off);
    *h = (struct header){.magic = "SHKHOME1",
                         .generation = generation + 1,
                         .length = off,
                         .count = n,
                         .data_crc = crc32(payload, off)};
    h->header_crc = crc32(h, 28);
    return valid_header(h) && decode(h);
}
static bool commit(void) {
    struct header h, check;
    if (!encode(&h))
        return false;
    unsigned slot = active ^ 1, base = start[slot], n = sectors(h.length);
    if (n && (!block_write(base + 1, payload, n) || !block_flush() ||
              !block_read(base + 1, verify, n) || memcmp(verify, payload, h.length)))
        return false;
    if (!block_write(base, &h, 1) || !block_flush() || !block_read(base, &check, 1) ||
        memcmp(&check, &h, SECTOR))
        return false;
    active = slot;
    generation = h.generation;
    status = "persistent (virtio)";
    dirty = false;
    return true;
}
const char *home_status(void) {
    return status;
}
bool home_online(void) {
    return mounted && !dirty;
}
uint64_t home_generation(void) {
    return generation;
}
const char *home_sync(void) {
    if (!mounted)
        return status;
    if (!dirty || commit())
        return NULL;
    status = "UNSAVED (disk error)";
    return "Disk error. Latest changes are in RAM only.";
}
const char *home_changed(void) {
    if (!mounted)
        return NULL;
    dirty = true;
    return home_sync();
}
