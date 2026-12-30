#include "devices.h"
/* Legacy little-endian virtio, split queues, one outstanding write at a time.
   DMA buffers are pinned in the kernel image, never on the stack. */
struct device {
    uint32_t base;
};
struct desc {
    uint64_t addr;
    uint32_t len;
    uint16_t flags, next;
};
struct completion {
    uint32_t id, len;
};
struct queue {
    struct device *dev;
    uint16_t id, count, seen;
    struct desc *table;
    volatile uint16_t *avail, *used;
    volatile struct completion *done;
};
enum { NEXT = 1, WRITE = 2, FLUSH = 1 << 9, READONLY = 1 << 5, MAC = 1 << 5 };
static struct device block, nic;
static struct queue disk, rx, tx;
static uint8_t rings[3][PAGE_SIZE * 8] __attribute__((aligned(PAGE_SIZE)));
static uint64_t image_offset;
static uint64_t dma(const void *p) {
    return (uintptr_t)p - image_offset;
}
static inline void barrier(void) {
#ifdef __riscv
    __asm__ volatile("fence iorw, iorw" ::: "memory");
#elif defined(__aarch64__)
    __asm__ volatile("dmb sy" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}
#ifdef __x86_64__
#define PORT(bits, op)                                                                             \
    static inline uint##bits##_t in##bits(uint16_t p) {                                            \
        uint##bits##_t v;                                                                          \
        __asm__ volatile("in" op " %1,%0" : "=a"(v) : "Nd"(p));                                    \
        return v;                                                                                  \
    }                                                                                              \
    static inline void out##bits(uint16_t p, uint##bits##_t v) {                                   \
        __asm__ volatile("out" op " %0,%1" ::"a"(v), "Nd"(p));                                     \
    }
PORT(8, "b")
PORT(16, "w")
PORT(32, "l")
static bool discover(void) {
    for (unsigned i = 0; i < 32; i++) {
        uint32_t cfg = 0x80000000u | (i << 11);
        out32(0xcf8, cfg);
        uint32_t id = in32(0xcfc);
        struct device *d = id == 0x10011af4 ? &block : id == 0x10001af4 ? &nic : NULL;
        if (!d || d->base)
            continue;
        out32(0xcf8, cfg + 16);
        uint32_t bar = in32(0xcfc);
        if (!(bar & 1) || bar < 0x101 || bar > 0xffc1)
            continue;
        out32(0xcf8, cfg + 4);
        out16(0xcfc, in16(0xcfc) | 5);
        d->base = bar & ~3u;
    }
    return true;
}
static void status(struct device *d, uint8_t v) {
    out8(d->base + 18, v);
}
static uint8_t state(struct device *d) {
    return in8(d->base + 18);
}
static uint32_t features(struct device *d) {
    return in32(d->base);
}
static void accept(struct device *d, uint32_t v) {
    out32(d->base + 4, v);
}
static uint8_t config(struct device *d, unsigned n) {
    return in8(d->base + 20 + n);
}
static unsigned select_queue(struct device *d, unsigned n) {
    out16(d->base + 14, n);
    return in32(d->base + 8) ? 0 : in16(d->base + 12);
}
static void enable(struct queue *q, uint32_t pfn) {
    out32(q->dev->base + 8, pfn);
}
static void notify(struct queue *q) {
    out16(q->dev->base + 16, q->id);
}
static void ack(struct device *d) {
    (void)in8(d->base + 19);
}
#else
#ifdef __riscv
static bool map_devices(void) {
    /* Keep the bootloader's upper-half mappings, add supervisor MMIO only
       when the low branch is empty. */
    uint64_t satp;
    __asm__ volatile("csrr %0,satp" : "=r"(satp));
    unsigned mode = satp >> 60;
    if (mode < 8 || mode > 10)
        return false;
    uint64_t *page = (void *)(direct_map + ((satp & ((1ULL << 44) - 1)) << 12));
    for (int shift = 30 + 9 * (int)(mode - 8); shift > 12; shift -= 9) {
        unsigned i = (0x10001000ULL >> shift) & 511;
        if (page[i])
            return false;
        uint64_t p = frame_take();
        if (p == NO_FRAME)
            return false;
        uint64_t *child = (void *)(direct_map + p);
        memset(child, 0, PAGE_SIZE);
        page[i] = (p >> 2) | 1;
        page = child;
    }
    for (unsigned i = 1; i <= 8; i++)
        page[i] = ((0x10000000 + i * PAGE_SIZE) >> 2) | 0xc7;
    __asm__ volatile("sfence.vma" ::: "memory");
    return true;
}
#endif
#define MM(d, off) (*(volatile uint32_t *)((uintptr_t)(d)->base + (off)))
static bool discover(void) {
#ifdef __riscv
    if (!map_devices())
        return false;
    unsigned start = 0x10001000, step = 0x1000, count = 8;
#else
    unsigned start = 0x0a000000, step = 0x200, count = 32;
#endif
    for (unsigned i = 0; i < count; i++) {
        struct device d = {start + i * step};
        if (MM(&d, 0) != 0x74726976 || MM(&d, 4) != 1)
            continue;
        uint32_t id = MM(&d, 8);
        if (id == 2 && !block.base)
            block = d;
        if (id == 1 && !nic.base)
            nic = d;
    }
    return true;
}
static void status(struct device *d, uint8_t v) {
    MM(d, 0x70) = v;
}
static uint8_t state(struct device *d) {
    return MM(d, 0x70);
}
static uint32_t features(struct device *d) {
    MM(d, 0x14) = 0;
    return MM(d, 0x10);
}
static void accept(struct device *d, uint32_t v) {
    MM(d, 0x24) = 0;
    MM(d, 0x20) = v;
    MM(d, 0x28) = PAGE_SIZE;
}
static uint8_t config(struct device *d, unsigned n) {
    return *(volatile uint8_t *)((uintptr_t)d->base + 0x100 + n);
}
static unsigned select_queue(struct device *d, unsigned n) {
    MM(d, 0x30) = n;
    if (MM(d, 0x40))
        return 0;
    unsigned count = MM(d, 0x34);
    return count > 256 ? 256 : count;
}
static void enable(struct queue *q, uint32_t pfn) {
    struct device *d = q->dev;
    MM(d, 0x38) = q->count;
    MM(d, 0x3c) = PAGE_SIZE;
    MM(d, 0x40) = pfn;
}
static void notify(struct queue *q) {
    MM(q->dev, 0x50) = q->id;
}
static void ack(struct device *d) {
    uint32_t v = MM(d, 0x60);
    if (v)
        MM(d, 0x64) = v;
}
#endif

static bool setup(struct queue *q, struct device *d, unsigned n, unsigned pool) {
    unsigned count = select_queue(d, n);
    uint8_t *p = rings[pool];
    uint64_t phys = dma(p);
    if (count < 8 || count > 1024 || (count & (count - 1)) || !phys || (phys & 4095) || phys >> 44)
        return false;
    q->dev = d;
    q->id = n;
    q->count = count;
    q->table = (void *)p;
    q->avail = (void *)(q->table + count);
    q->avail[0] = 1;
    unsigned offset = (sizeof(struct desc) * count + 6 + 2 * count + 4095) & ~4095u;
    q->used = (void *)(p + offset);
    q->done = (void *)(p + offset + 4);
    barrier();
    enable(q, phys >> 12);
    return true;
}
static bool start(struct device *d, uint32_t required, uint32_t forbidden) {
    if (!d->base)
        return false;
    status(d, 0);
    barrier();
    if (state(d))
        return false;
    status(d, 1);
    status(d, 3);
    uint32_t offered = features(d);
    if ((offered & required) != required || (offered & forbidden))
        return false;
    accept(d, required);
    return true;
}
static void submit(struct queue *q, unsigned head) {
    uint16_t i = q->avail[1];
    q->avail[2 + i % q->count] = head;
    barrier();
    q->avail[1] = i + 1;
    barrier();
    notify(q);
}
static bool poll(struct queue *q, struct completion *c) {
    if (q->used[1] == q->seen)
        return false;
    barrier();
    *c = q->done[q->seen % q->count];
    q->seen++;
    ack(q->dev);
    return true;
}
static bool wait_one(struct queue *q) {
    struct completion c;
    for (unsigned i = 0; i < 4000000; i++) {
        if (poll(q, &c))
            return c.id == 0;
        cpu_relax();
    }
    return false;
}
static bool disk_ok, net_ok;
static uint8_t mac[6];
static struct {
    uint32_t type, reserved;
    uint64_t sector;
} request;
static volatile uint8_t result;
static uint8_t bounce[32 * SECTOR] __attribute__((aligned(PAGE_SIZE)));
static bool transfer(unsigned type, unsigned sector, unsigned size) {
    if (!disk_ok)
        return false;
    request.type = type;
    request.sector = sector;
    result = 0xff;
    disk.table[0] = (struct desc){dma(&request), 16, NEXT, size ? 1 : 2};
    disk.table[1] = (struct desc){dma(bounce), size, NEXT | (type == 0 ? WRITE : 0), 2};
    disk.table[2] = (struct desc){dma((const void *)&result), 1, WRITE, 0};
    submit(&disk, 0);
    if (!wait_one(&disk) || result != 0) {
        disk_ok = false;
        status(&block, 0);
        return false;
    }
    return true;
}
bool block_available(void) {
    return disk_ok;
}
static bool io(unsigned sector, void *buffer, unsigned count, bool write) {
    if (!count || sector >= DISK_SECTORS || count > DISK_SECTORS - sector || !disk_ok)
        return false;
    uint8_t *p = buffer;
    while (count) {
        unsigned n = count > 32 ? 32 : count;
        if (write)
            memcpy(bounce, p, n * SECTOR);
        if (!transfer(write ? 1 : 0, sector, n * SECTOR))
            return false;
        if (!write)
            memcpy(p, bounce, n * SECTOR);
        p += n * SECTOR;
        sector += n;
        count -= n;
    }
    return true;
}
bool block_read(unsigned s, void *p, unsigned n) {
    return io(s, p, n, false);
}
bool block_write(unsigned s, const void *p, unsigned n) {
    return s && io(s, (void *)p, n, true);
}
bool block_flush(void) {
    return transfer(4, 0, 0);
}
enum { VNET_HDR = 10, MTU_BUF = 2048, RX_BUFFERS = 8 };
static uint8_t in[RX_BUFFERS][MTU_BUF], out[MTU_BUF];
const uint8_t *ethernet_mac(void) {
    return net_ok ? mac : NULL;
}
bool ethernet_send(const uint8_t *frame, unsigned len) {
    if (!net_ok || len < 14 || len > 1514)
        return false;
    memcpy(out + VNET_HDR, frame, len);
    tx.table[0] = (struct desc){dma(out), VNET_HDR + len, 0, 0};
    submit(&tx, 0);
    if (!wait_one(&tx)) {
        net_ok = false;
        status(&nic, 0);
        return false;
    }
    return true;
}
int ethernet_receive(uint8_t *frame, unsigned cap) {
    if (!net_ok)
        return -1;
    struct completion c;
    if (!poll(&rx, &c))
        return 0;
    if (c.id >= RX_BUFFERS || c.len > MTU_BUF) {
        net_ok = false;
        status(&nic, 0);
        return -1;
    }
    unsigned n = c.len > VNET_HDR ? c.len - VNET_HDR : 0;
    if (n > cap)
        n = 0;
    if (n)
        memcpy(frame, in[c.id] + VNET_HDR, n);
    submit(&rx, c.id);
    return n;
}
void devices_init(uint64_t phys, uint64_t virt) {
    image_offset = virt - phys;
    if (!discover())
        return;
    if (start(&block, FLUSH, READONLY)) {
        uint64_t sectors = 0;
        for (int i = 7; i >= 0; i--)
            sectors = (sectors << 8) | config(&block, i);
        if (sectors == DISK_SECTORS && setup(&disk, &block, 0, 0)) {
            status(&block, 7);
            disk_ok = state(&block) == 7;
        }
    }
    if (block.base && !disk_ok)
        status(&block, 0);
    if (start(&nic, MAC, 0) && setup(&rx, &nic, 0, 1) && setup(&tx, &nic, 1, 2)) {
        for (unsigned i = 0; i < 6; i++)
            mac[i] = config(&nic, i);
        status(&nic, 7);
        net_ok = state(&nic) == 7;
        if (net_ok)
            for (unsigned i = 0; i < RX_BUFFERS; i++) {
                rx.table[i] = (struct desc){dma(in[i]), MTU_BUF, WRITE, 0};
                submit(&rx, i);
            }
    }
    if (nic.base && !net_ok)
        status(&nic, 0);
}
