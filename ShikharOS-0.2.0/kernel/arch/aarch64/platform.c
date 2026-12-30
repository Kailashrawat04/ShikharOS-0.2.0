#include "os.h"
/* This board port targets QEMU virt's PL011. Also map the virtio MMIO aperture.
   The Limine higher-half mappings and TTBR1 remain intact. */
static uint64_t tables[4][512] __attribute__((aligned(4096)));
#define UART 0x09000000UL
#define REG(offset) (*(volatile uint32_t *)(UART + (offset)))
void platform_init(uint64_t phys, uint64_t virt) {
    uint64_t base = (uintptr_t)tables - virt + phys;
    tables[0][0] = (base + 4096) | 3;
    tables[1][0] = (base + 8192) | 3;
    tables[2][(UART >> 21) & 511] = (base + 12288) | 3;
    tables[3][0] = UART | (3ULL << 53) | (1 << 10) | (2 << 2) | 3;
    tables[2][0xa000000 >> 21] = 0xa000000 | (3ULL << 53) | (1 << 10) | (2 << 2) | 1;
    uint64_t mair, tcr;
    __asm__ volatile("mrs %0, mair_el1\nmrs %1, tcr_el1" : "=r"(mair), "=r"(tcr));
    mair &= ~(255ULL << 16); /* Attr2 = Device-nGnRnE. */
    tcr &= ~(1ULL << 7);
    __asm__ volatile("dsb sy\nmsr mair_el1,%0\nmsr ttbr0_el1,%1\nmsr tcr_el1,%2\n"
                     "isb\ntlbi vmalle1\ndsb sy\nisb" ::"r"(mair),
                     "r"(base), "r"(tcr)
                     : "memory");
    REG(0x30) = 0;
    REG(0x24) = 13;
    REG(0x28) = 1;
    REG(0x2c) = 0x70;
    REG(0x30) = 0x301;
}
void serial_send(char c) {
    for (int n = 100000; n; n--)
        if (!(REG(0x18) & 32)) {
            REG(0) = (uint8_t)c;
            return;
        }
}
int platform_read(void) {
    return (REG(0x18) & 16) ? -1 : (int)(REG(0) & 255);
}
void cpu_relax(void) {
    __asm__ volatile("yield");
}
_Noreturn void halt(void) {
    for (;;)
        __asm__ volatile("wfi");
}
extern char vectors[];
void traps_init(void) {
    __asm__ volatile("msr vbar_el1,%0\nisb" ::"r"(vectors) : "memory");
}
