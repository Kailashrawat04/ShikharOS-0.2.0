#include "api.h"
_Noreturn void _start(void) {
    print("Hello from a ShikharOS user process.\n");
    yield_cpu();
    print("hello: resumed in ring 3\n");
    finish();
}
