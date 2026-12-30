#include "os.h"

/* Trusted embedded ELF64 applications only. One RX page and one stack page
   per task. The upper half contains the kernel's supervisor-only mappings.
   No guest file is ever interpreted as an executable. */
enum { BASE = 0x400000, STACK = 0x41f000, N_PAGES = 6 };
struct context {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, di, si, bp, bx, dx, cx, ax;
    uint64_t vector, error, ip, cs, flags, sp, ss;
};
_Static_assert(sizeof(struct context) == 22 * 8, "user.S frame size");
struct program {
    const char *name;
    const uint8_t *start, *end;
};
extern const uint8_t elf_hello[], elf_counter[], elf_fault[], elf_compute[], elf_end[];
static const struct program programs[] = {{"hello", elf_hello, elf_counter},
                                          {"counter", elf_counter, elf_fault},
                                          {"fault-demo", elf_fault, elf_compute},
                                          {"compute", elf_compute, elf_end}};
struct task {
    struct context ctx;
    const struct program *app;
    uint64_t pages[N_PAGES];
    unsigned count;
    bool ready;
};
extern void enter_task(struct context *, uint64_t);
static uint64_t *mapped(uint64_t p) {
    return (uint64_t *)(p + direct_map);
}
static void release(struct task *t) {
    while (t->count) {
        uint64_t p = t->pages[--t->count];
        memset(mapped(p), 0, PAGE_SIZE);
        if (!frame_return(p))
            panic("task_frame");
    }
    t->ready = false;
}
struct __attribute__((packed)) elf_header {
    uint8_t id[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phsize, phnum, shsize, shnum, shstr;
};
struct __attribute__((packed)) segment {
    uint32_t type, flags;
    uint64_t offset, va, pa, filesz, memsz, align;
};
static bool prepare(struct task *t, const struct program *app) {
    uintptr_t cr3, cr4;
    __asm__ volatile("mov %%cr3,%0; mov %%cr4,%1" : "=r"(cr3), "=r"(cr4));
    if (cr4 & (1 << 12))
        return false; /* This port uses four levels. */
    uint64_t size = (uintptr_t)app->end - (uintptr_t)app->start;
    const struct elf_header *elf = (const void *)app->start;
    if (size < sizeof *elf + sizeof(struct segment) || memcmp(elf->id, "\177ELF\2\1\1", 7) ||
        elf->machine != 62 || elf->type != 2 || elf->phnum != 1 || elf->phoff != sizeof *elf ||
        elf->phsize != sizeof(struct segment))
        return false;
    const struct segment *seg = (const void *)(app->start + elf->phoff);
    if (seg->type != 1 || seg->flags != 5 || seg->va != BASE || seg->memsz > PAGE_SIZE ||
        seg->filesz > seg->memsz || seg->offset > size || seg->filesz > size - seg->offset ||
        elf->entry < BASE || elf->entry >= BASE + seg->filesz)
        return false;
    for (unsigned i = 0; i < N_PAGES; i++) {
        uint64_t p = frame_take();
        if (p == NO_FRAME) {
            release(t);
            return false;
        }
        t->pages[t->count++] = p;
        memset(mapped(p), 0, PAGE_SIZE);
    }
    uint64_t *pml4 = mapped(t->pages[0]);
    memcpy(pml4 + 256, mapped(cr3 & 0x000ffffffffff000ULL) + 256, 2048);
    for (unsigned i = 256; i < 512; i++)
        pml4[i] &= ~4ULL;
    pml4[0] = t->pages[1] | 7;
    mapped(t->pages[1])[0] = t->pages[2] | 7;
    mapped(t->pages[2])[BASE >> 21] = t->pages[3] | 7;
    mapped(t->pages[3])[0] = t->pages[4] | 5;
    uint32_t efer, upper;
    __asm__ volatile("rdmsr" : "=a"(efer), "=d"(upper) : "c"(0xc0000080u));
    uint64_t nx = (efer & (1 << 11)) ? (1ULL << 63) : 0;
    mapped(t->pages[3])[(STACK - BASE) / PAGE_SIZE] = t->pages[5] | 7 | nx;
    memcpy(mapped(t->pages[4]), app->start + seg->offset, seg->filesz);
    t->ctx = (struct context){
        .ip = elf->entry, .cs = 0x23, .flags = 0x202, .sp = STACK + PAGE_SIZE - 8, .ss = 0x1b};
    t->app = app;
    t->ready = true;
    return true;
}
static uint64_t write_user(struct task *t) {
    uint64_t addr = t->ctx.di, n = t->ctx.si, base = addr & ~4095ULL;
    if ((base != BASE && base != STACK) || n > PAGE_SIZE - (addr - base))
        return UINT64_MAX;
    const char *p = (const char *)mapped(t->pages[base == BASE ? 4 : 5]) + (addr - base);
    for (uint64_t i = 0; i < n; i++)
        put(p[i]);
    return n;
}
static void schedule(struct task *t) {
    for (unsigned budget = 0; budget < 128; budget++) {
        enter_task(&t->ctx, t->pages[0]);
        if (t->ctx.vector == 32)
            return;
        if (t->ctx.vector != 128) {
            say(t->app->name);
            say(": stopped on user exception ");
            number(t->ctx.vector);
            put('\n');
            release(t);
            return;
        }
        switch (t->ctx.ax) {
        case 1:
            t->ctx.ax = write_user(t);
            break;
        case 2:
            t->ctx.ax = 0;
            return;
        case 3:
            release(t);
            return;
        default:
            t->ctx.ax = UINT64_MAX;
            break;
        }
    }
    release(t);
}
void run_users(const char *arg) {
    struct task tasks[2] = {0};
    const struct program *first = NULL, *second = NULL;
    if (equal(arg, "demo")) {
        first = &programs[0];
        second = &programs[1];
    } else if (equal(arg, "preempt")) {
        first = &programs[3];
        second = &programs[1];
    } else if (equal(arg, "isolation")) {
        first = &programs[2];
        second = &programs[1];
    } else
        for (unsigned i = 0; i < ARRAY_LEN(programs); i++) {
            if (equal(arg, programs[i].name) || (length(arg) > 9 && !memcmp(arg, "/usr/bin/", 9) &&
                                                 equal(arg + 9, programs[i].name)))
                first = &programs[i];
        }
    if (!first) {
        line("Usage: run hello|counter|fault-demo|compute|demo|isolation|preempt");
        return;
    }
    if (!prepare(&tasks[0], first) || (second && !prepare(&tasks[1], second))) {
        release(&tasks[0]);
        release(&tasks[1]);
        line("Unable to start task");
        return;
    }
    for (unsigned i = 0; i < 256 && (tasks[0].ready || tasks[1].ready); i++)
        for (unsigned j = 0; j < 2; j++)
            if (tasks[j].ready)
                schedule(&tasks[j]);
    if (tasks[0].ready || tasks[1].ready)
        line("Task budget reached");
    release(&tasks[0]);
    release(&tasks[1]);
}
