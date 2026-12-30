#pragma once
/* Private x86-64 ABI. These calls do not use a hosted libc. */
static inline long request(long number, const char *buf, unsigned long n) {
    __asm__ volatile("int $0x80" : "+a"(number) : "D"(buf), "S"(n) : "memory", "cc");
    return number;
}
#define print(s) ((void)request(1, (s), sizeof(s) - 1))
static inline void yield_cpu(void) {
    (void)request(2, 0, 0);
}
_Noreturn static inline void finish(void) {
    (void)request(3, 0, 0);
    __builtin_unreachable();
}
