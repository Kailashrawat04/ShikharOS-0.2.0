#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "fs.h"

static unsigned char fake_ram[160 * PAGE_SIZE] __attribute__((aligned(PAGE_SIZE)));
uint64_t direct_map;
void test_disk(void);
int main(void) {
    direct_map = (uintptr_t)fake_ram;
    struct limine_memmap_entry main_ram = {PAGE_SIZE + 1, 135 * PAGE_SIZE, LIMINE_MEMMAP_USABLE};
    struct limine_memmap_entry reserved = {0, PAGE_SIZE, LIMINE_MEMMAP_RESERVED};
    struct limine_memmap_entry *entries[] = {&main_ram, &reserved};
    struct limine_memmap_response map = {.entry_count = 2, .entries = entries};
    assert(!memory_init(NULL));
    reserved.length = 3 * PAGE_SIZE;
    assert(!memory_init(&map));
    reserved.length = PAGE_SIZE;
    main_ram.base = UINT64_MAX - 1;
    assert(!memory_init(&map));
    main_ram.base = PAGE_SIZE + 1;
    assert(memory_init(&map) && memory_test());
    main_ram.length = 32ULL << 30;
    assert(memory_init(&map) && usable_pages() == 4194304u);
    main_ram.length = 135 * PAGE_SIZE;
    assert(memory_init(&map));
    assert(usable_pages() == 134 && free_pages() == 134);
    assert(!frame_return(0) && !frame_return(1));
    for (unsigned i = 0; i < 134; i++)
        assert(frame_take() == (i + 2) * PAGE_SIZE);
    assert(frame_take() == NO_FRAME && free_pages() == 0);
    for (unsigned i = 0; i < 134; i++)
        assert(frame_return((i + 2) * PAGE_SIZE));
    assert(!frame_return(4096 * 2));
    char out[PATH_CAP], long_name[256];
    assert(resolve("/home/guest", "../guest/./../..//etc/hostname", out));
    assert(equal(out, "/etc/hostname"));
    assert(!resolve("/", "/etc/hostname/child", out));
    assert(resolve("/", "../../../../", out) && equal(out, "/"));
    memset(long_name, 'x', 255);
    long_name[255] = 0;
    assert(!resolve("/", long_name, out));
    assert(fs_create("/etc/hostname", false, "no", false));
    assert(fs_create("/tmpA", false, "no", false));
    assert(fs_create("/tmp/missing/a", false, "no", false));
    assert(!fs_create("/tmp/a", true, NULL, false));
    assert(!fs_create("/tmp/a/msg", false, "word", false));
    assert(!fs_create("/tmp/a/msg", false, "2", true));
    assert(equal(find_file("/tmp/a/msg")->text, "word2"));
    assert(fs_unlink("/tmp/a", "/"));
    static char large[PAGE_SIZE + 1];
    memset(large, 'a', PAGE_SIZE);
    assert(fs_create("/tmp/a/msg", false, large, false));
    large[PAGE_SIZE - 1] = 0;
    assert(!fs_create("/tmp/a/msg", false, large, false));
    assert(fs_create("/tmp/a/msg", false, "a", true));
    assert(!fs_unlink("/tmp/a/msg", "/"));
    assert(!fs_unlink("/tmp/a", "/"));
    assert(usable_pages() == free_pages());
    unsigned created = 0;
    for (unsigned i = 0; i < 160; i++) {
        snprintf(out, sizeof out, "/tmp/s%u", i);
        if (fs_create(out, false, "data", false))
            break;
        created++;
    }
    assert(created > 0 && created < 96);
    for (unsigned i = 0; i < created; i++) {
        snprintf(out, sizeof out, "/tmp/s%u", i);
        assert(!fs_unlink(out, "/"));
    }
    assert(free_pages() == 134);
    test_disk();
    assert(free_pages() == 134);
    puts("PASS host: six failed I/O steps, active slot preserved, retry succeeded");
    puts("PASS host: map validation, page reuse, path resolution, read-only and RAM file limits");
}
