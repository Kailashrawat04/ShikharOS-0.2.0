#include "api.h"
/* Finite CPU work, with no explicit yield. Use run preempt to observe
   timer scheduling with a second runnable program. */
_Noreturn void _start(void) {
    print("compute: start\n");
    for (volatile unsigned i = 0; i < 12000000; i++) {
    }
    print("compute: done\n");
    finish();
}
