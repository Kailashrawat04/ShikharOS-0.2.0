#include "os.h"
void put(char c) {
    if (c == '\n')
        serial_send('\r');
    serial_send(c);
    display_put(c);
}
void say(const char *s) {
    while (*s)
        put(*s++);
}
void line(const char *s) {
    say(s);
    put('\n');
}
void number(uint64_t n) {
    char buf[21];
    unsigned i = 0;
    do {
        buf[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    while (i)
        put(buf[--i]);
}
void hex(uint64_t n) {
    say("0x");
    for (int i = 60; i >= 0; i -= 4)
        put("0123456789abcdef"[(n >> i) & 15]);
}
void console_clear(void) {
    const char *esc = "\033[2J\033[H";
    while (*esc)
        serial_send(*esc++);
    display_clear();
}
_Noreturn void fault(uint64_t vector, uint64_t pc, uint64_t error) {
    display_color(0xff866b);
    say("\nstage=cpu event=fault result=halt vector=");
    number(vector);
    say(" pc=");
    hex(pc);
    say(" error=");
    hex(error);
    put('\n');
    halt();
}
_Noreturn void panic(const char *reason) {
    display_color(0xff866b);
    say("\nstage=boot event=panic result=halt reason=");
    line(reason);
    halt();
}
