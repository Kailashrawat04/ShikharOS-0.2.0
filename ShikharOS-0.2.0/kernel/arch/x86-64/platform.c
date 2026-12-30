#include "os.h"
static inline uint8_t in8(uint16_t p) {
    uint8_t v;
    __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}
static inline void out8(uint16_t p, uint8_t v) {
    __asm__ volatile("outb %0,%1" ::"a"(v), "Nd"(p));
}
enum { UART = 0x3f8 };
static bool serial;
void platform_init(uint64_t phys, uint64_t virt) {
    (void)phys;
    (void)virt;
    out8(UART + 1, 0);
    out8(UART + 3, 0x80);
    out8(UART, 1);
    out8(UART + 1, 0);
    out8(UART + 3, 3);
    out8(UART + 2, 0xc7);
    out8(UART + 4, 0x0b);
    serial = in8(UART + 5) != 0xff;
    /* Enable the first PS/2 port, using the firmware scan set 1 translation. */
    for (int i = 0; i < 10000 && (in8(0x64) & 2); i++)
        cpu_relax();
    out8(0x64, 0xae);
}
void serial_send(char c) {
    if (!serial)
        return;
    for (int i = 0; i < 100000; i++) {
        if (in8(UART + 5) & 32) {
            out8(UART, (uint8_t)c);
            return;
        }
    }
}
void cpu_relax(void) {
    __asm__ volatile("pause");
}
_Noreturn void halt(void) {
    for (;;)
        __asm__ volatile("cli; hlt");
}
static int keyboard(void) {
    static const char basic[] =
        "\0\0331234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'\x60\0\\zxcvbnm,./\0*\0 ";
    static const char shifted[] =
        "\0\033!@#$%^&*()_+\b\tQWERTYUIOP{}\r\0ASDFGHJKL:\"\x7e\0|ZXCVBNM<>?\0*\0 ";
    static unsigned shifts;
    static bool ext, caps, ctrl;
    uint8_t status = in8(0x64);
    if (!(status & 1))
        return -1;
    uint8_t sc = in8(0x60);
    if (status & 0x20)
        return -1;
    if (sc == 0xe0) {
        ext = true;
        return -1;
    }
    if (ext) {
        ext = false;
        if (sc == 0x48)
            return 0x10;
        if (sc == 0x50)
            return 0x0e;
        if (sc == 0x1c)
            return '\r';
        return -1;
    }
    bool release = (sc & 0x80) != 0;
    sc &= 0x7f;
    if (sc == 42 || sc == 54) {
        unsigned mask = (sc == 42) ? 1 : 2;
        if (release)
            shifts &= ~mask;
        else
            shifts |= mask;
        return -1;
    }
    if (sc == 29) {
        ctrl = !release;
        return -1;
    }
    if (release)
        return -1;
    if (sc == 58) {
        caps = !caps;
        return -1;
    }
    if (sc >= sizeof basic - 1)
        return -1;
    char c = basic[sc];
    if (ctrl && c >= 'a' && c <= 'z')
        return c - 'a' + 1;
    bool upper = shifts != 0;
    if (caps && c >= 'a' && c <= 'z')
        upper = !upper;
    return upper ? shifted[sc] : c;
}
int platform_read(void) {
    if (serial && (in8(UART + 5) & 1))
        return in8(UART);
    return keyboard();
}

struct __attribute__((packed)) gate {
    uint16_t lo, selector;
    uint8_t ist, flags;
    uint16_t mid;
    uint32_t hi, reserved;
};
struct __attribute__((packed)) table_ptr {
    uint16_t limit;
    uint64_t base;
};
/* Segments include the accessed bit. TSS descriptor remains writable for LTR. */
static uint64_t gdt[] = {0,
                         0x00af9b000000ffffULL,
                         0x00cf93000000ffffULL,
                         0x00cff3000000ffffULL,
                         0x00affb000000ffffULL,
                         0,
                         0};
static struct __attribute__((packed)) {
    uint32_t reserved;
    uint64_t rsp0, rest[11];
    uint16_t end, iomap;
} tss;
_Static_assert(sizeof tss == 104, "x86-64 TSS layout");
static unsigned char interrupt_stack[16384] __attribute__((aligned(16)));
extern char user_gate[];
static struct gate idt[256] __attribute__((aligned(16)));
extern const uintptr_t handlers[];
extern void install_tables(const struct table_ptr *, const struct table_ptr *);
void traps_init(void) {
    for (unsigned i = 0; i < 256; i++) {
        uintptr_t a = handlers[i < 32 ? i : 32];
        idt[i] = (struct gate){a, 8, 0, 0x8e, a >> 16, a >> 32, 0};
    }
    uintptr_t gate = (uintptr_t)user_gate;
    idt[128] = (struct gate){gate, 8, 0, 0xee, gate >> 16, gate >> 32, 0};
    uintptr_t t = (uintptr_t)&tss;
    tss.rsp0 = (uintptr_t)interrupt_stack + sizeof interrupt_stack;
    tss.iomap = sizeof tss;
    gdt[5] =
        (sizeof tss - 1) | ((t & 0xffffff) << 16) | (0x89ULL << 40) | (((t >> 24) & 255) << 56);
    gdt[6] = t >> 32;
    const struct table_ptr gd = {sizeof gdt - 1, (uintptr_t)gdt},
                           id = {sizeof idt - 1, (uintptr_t)idt};
    install_tables(&gd, &id);
    __asm__ volatile("ltr %w0" ::"r"((uint16_t)40) : "memory");
}

volatile uint64_t timer_ticks;
extern char timer_entry[];

/* The bootloader masks LINT0. Route the emulated PIC through the local
   APIC in virtual wire mode. Temporarily map its page without caching. */
static void route_pic(void) {
    uint32_t a, b, c, d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1), "c"(0));
    if (!(d & (1u << 9)))
        return;
    __asm__ volatile("rdmsr" : "=a"(a), "=d"(d) : "c"(0x1bu));
    if (!(a & (1u << 11)))
        return;
    if (a & (1u << 10)) {
        __asm__ volatile("wrmsr" ::"c"(0x835u), "a"(0x700u), "d"(0));
        return;
    }
    uint64_t cr4;
    __asm__ volatile("mov %%cr4,%0" : "=r"(cr4));
    if (cr4 & (1 << 12))
        return; /* Mapping below uses four levels. */
    uint64_t apic = (((uint64_t)d << 32) | a) & 0x000ffffffffff000ULL;
    uint64_t tables[3];
    for (unsigned i = 0; i < 3; i++) {
        tables[i] = frame_take();
        if (tables[i] == NO_FRAME)
            panic("apic_map");
        memset((void *)(direct_map + tables[i]), 0, PAGE_SIZE);
    }
    uint64_t cr3;
    __asm__ volatile("mov %%cr3,%0" : "=r"(cr3));
    volatile uint64_t *root = (void *)(direct_map + (cr3 & 0x000ffffffffff000ULL));
    uint64_t save = root[0];
    for (unsigned i = 0; i < 2; i++)
        *(uint64_t *)(direct_map + tables[i]) = tables[i + 1] | 3;
    ((uint64_t *)(direct_map + tables[2]))[1] = apic | 0x1b;
    root[0] = tables[0] | 3;
    __asm__ volatile("mov %0,%%cr3" ::"r"(cr3) : "memory");
    *(volatile uint32_t *)0x1350 = 0x700;
    (void)*(volatile uint32_t *)0x1350;
    root[0] = save;
    __asm__ volatile("mov %0,%%cr3" ::"r"(cr3) : "memory");
    for (unsigned i = 0; i < 3; i++)
        frame_return(tables[i]);
}

void timer_init(void) {
    route_pic();
    /* QEMU PC/q35: remap both legacy PICs, then enable IRQ0 only. */
    uintptr_t a = (uintptr_t)timer_entry;
    idt[32] = (struct gate){a, 8, 0, 0x8e, a >> 16, a >> 32, 0};
    out8(0x20, 0x11);
    out8(0xa0, 0x11);
    out8(0x21, 32);
    out8(0xa1, 40);
    out8(0x21, 4);
    out8(0xa1, 2);
    out8(0x21, 1);
    out8(0xa1, 1);
    out8(0x21, 0xfe);
    out8(0xa1, 0xff);
    const uint16_t divider = 1193182 / 200;
    out8(0x43, 0x36);
    out8(0x40, divider & 255);
    out8(0x40, divider >> 8);
    /* Verify delivery before sleeping. A board without a routed PIT can
       continue to use the polling monitor. */
    __asm__ volatile("sti" ::: "memory");
    for (unsigned i = 0; i < 2000000 && timer_ticks < 2; i++)
        cpu_relax();
    __asm__ volatile("cli" ::: "memory");
}
void idle_once(void) {
    if (timer_ticks >= 2)
        __asm__ volatile("sti; hlt; cli" ::: "memory");
    else
        cpu_relax();
}
