#include "os.h"
/* QEMU virt with OpenSBI legacy console extensions. */
static long sbi(long function, long arg) {
    register long a0 __asm__("a0") = arg;
    register long a7 __asm__("a7") = function;
    __asm__ volatile("ecall" : "+r"(a0) : "r"(a7) : "memory");
    return a0;
}
void platform_init(uint64_t phys, uint64_t virt) {
    (void)phys;
    (void)virt;
}
void serial_send(char c) {
    (void)sbi(1, (unsigned char)c);
}
int platform_read(void) {
    return (int)sbi(2, 0);
}
void cpu_relax(void) {
    __asm__ volatile("nop");
}
_Noreturn void halt(void) {
    for (;;)
        __asm__ volatile("wfi");
}
extern char vector_base[];
void traps_init(void) {
    __asm__ volatile("csrw stvec,%0" ::"r"(vector_base) : "memory");
}
