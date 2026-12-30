/* In-memory block device with explicit failure injection. */
#include <assert.h>
#include "devices.h"
#include "fs.h"
static uint8_t media[DISK_SECTORS * SECTOR], slot[1023 * SECTOR];
static unsigned step, fail_at;
bool block_available(void) {
    return true;
}
bool block_read(unsigned s, void *p, unsigned n) {
    assert(s + n <= DISK_SECTORS);
    if (++step == fail_at)
        return false;
    memcpy(p, media + s * SECTOR, n * SECTOR);
    return true;
}
bool block_write(unsigned s, const void *p, unsigned n) {
    assert(s && s + n <= DISK_SECTORS);
    if (++step == fail_at)
        return false;
    memcpy(media + s * SECTOR, p, n * SECTOR);
    return true;
}
bool block_flush(void) {
    return ++step != fail_at;
}
void test_disk(void) {
    memcpy(media, "SHIKHAR-DATA-v1", 15);
    /* mkdisk.py header for the first empty snapshot */
    const uint8_t h[] = {83, 72, 75, 72, 79, 77, 69, 49, 1, 0, 0, 0, 0,  0,   0,   0,
                         0,  0,  0,  0,  0,  0,  0,  0,  0, 0, 0, 0, 46, 143, 238, 156};
    memcpy(media + SECTOR, h, sizeof h);
    home_mount();
    assert(home_generation() == 1 && home_online());
    for (unsigned i = 1; i <= 6; i++) {
        unsigned active = home_generation() % 2 ? 1 : 1024;
        memcpy(slot, media + active * SECTOR, sizeof slot);
        step = 0;
        fail_at = i;
        assert(fs_create(HOME_ROOT "/note", false, "hello", true));
        assert(!home_online() && step == i);
        assert(!memcmp(slot, media + active * SECTOR, sizeof slot));
        fail_at = 0;
        assert(!home_sync() && home_online());
        assert(home_generation() == 1 + i);
    }
    assert(equal(find_file(HOME_ROOT "/note")->text, "hellohellohellohellohellohello"));
    assert(!fs_unlink(HOME_ROOT "/note", "/"));
}
