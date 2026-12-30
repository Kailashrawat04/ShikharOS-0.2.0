#include "api.h"
_Noreturn void _start(void) {
    for (char i = '1'; i <= '3'; i++) {
        char msg[] = "counter: 0\n";
        msg[9] = i;
        request(1, msg, sizeof msg - 1);
        yield_cpu();
    }
    finish();
}
