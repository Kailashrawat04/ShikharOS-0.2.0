#include "os.h"

/* Compact indices avoid allocating metadata for holes in the physical map. */
enum { MAX_FRAMES = 4 * 1024 * 1024, MAX_RANGES = 512 };
struct extent {
    uint64_t base;
    unsigned start, count;
};
static struct extent ranges[MAX_RANGES];
static uint64_t available[MAX_FRAMES / 64];
static unsigned nr, total, remaining;
uint64_t usable_pages(void) {
    return total;
}
uint64_t free_pages(void) {
    return remaining;
}

bool memory_init(const struct limine_memmap_response *map) {
    nr = total = remaining = 0;
    if (!map || !map->entries || map->entry_count > 16384)
        return false;
    for (uint64_t i = 0; i < map->entry_count; i++) {
        struct limine_memmap_entry *m = map->entries[i];
        if (!m || m->length > UINT64_MAX - m->base)
            return false;
    }
    for (uint64_t i = 0; i < map->entry_count; i++) {
        struct limine_memmap_entry *m = map->entries[i];
        if (m->type != LIMINE_MEMMAP_USABLE || m->length < PAGE_SIZE)
            continue;
        uint64_t lo = (m->base + PAGE_SIZE - 1) & ~4095ULL;
        uint64_t hi = (m->base + m->length) & ~4095ULL;
        if (!lo)
            lo = PAGE_SIZE;
        if (lo >= hi)
            continue;
        for (uint64_t j = 0; j < map->entry_count; j++) {
            struct limine_memmap_entry *other = map->entries[j];
            if (j != i && other->length && lo < other->base + other->length && other->base < hi)
                return false;
        }
        uint64_t count = (hi - lo) / PAGE_SIZE;
        /* Large guests can still boot. Memory beyond the bitmap's
           capacity is never handed to callers or counted as managed. */
        if (total == MAX_FRAMES || nr == MAX_RANGES)
            break;
        if (count > MAX_FRAMES - total)
            count = MAX_FRAMES - total;
        if (lo + count * PAGE_SIZE - 1 > UINT64_MAX - direct_map)
            return false;
        ranges[nr++] = (struct extent){lo, total, (unsigned)count};
        total += (unsigned)count;
    }
    memset(available, 0, sizeof available);
    for (unsigned i = 0; i < total / 64; i++)
        available[i] = UINT64_MAX;
    if (total % 64)
        available[total / 64] = (1ULL << (total % 64)) - 1;
    remaining = total;
    return total >= 2;
}
uint64_t frame_take(void) {
    for (unsigned i = 0; i < (total + 63) / 64; i++) {
        if (!available[i])
            continue;
        unsigned idx = i * 64 + __builtin_ctzll(available[i]);
        for (unsigned j = 0; j < nr; j++) {
            struct extent *r = &ranges[j];
            if (idx < r->start + r->count) {
                available[i] &= available[i] - 1;
                remaining--;
                return r->base + (uint64_t)(idx - r->start) * PAGE_SIZE;
            }
        }
    }
    return NO_FRAME;
}
bool frame_return(uint64_t p) {
    if (p % PAGE_SIZE)
        return false;
    for (unsigned j = 0; j < nr; j++) {
        struct extent *r = &ranges[j];
        if (p < r->base || (p - r->base) / PAGE_SIZE >= r->count)
            continue;
        unsigned idx = r->start + (unsigned)((p - r->base) / PAGE_SIZE);
        uint64_t mask = 1ULL << (idx % 64);
        if (available[idx / 64] & mask)
            return false;
        available[idx / 64] |= mask;
        remaining++;
        return true;
    }
    return false;
}
bool memory_test(void) {
    unsigned before = remaining;
    if (before < 2)
        return false;
    uint64_t x = frame_take(), y = frame_take();
    if (x == NO_FRAME || y == NO_FRAME || x == y || (x | y) % PAGE_SIZE)
        return false;
#ifndef HOST_TEST
    volatile uint64_t *a = (void *)(direct_map + x), *b = (void *)(direct_map + y);
    *a = 0x12345678;
    *b = 0x87654321;
    if (*a != 0x12345678 || *b != 0x87654321)
        return false;
    *a = 0;
    *b = 0;
#endif
    return frame_return(y) && frame_return(x) && !frame_return(x) && remaining == before;
}
