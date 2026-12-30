#include "api.h"
_Noreturn void _start(void) {
    /* Exercise argument checking and a controlled user exception. */
    if (request(1, (const char *)0, 1) == -1)
        print("Invalid buffer rejected\n");
    __asm__ volatile("ud2");
    __builtin_unreachable();
}
