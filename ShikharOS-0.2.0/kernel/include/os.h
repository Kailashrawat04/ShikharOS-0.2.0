#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limine.h>

#define VERSION "0.2.0"
#define PAGE_SIZE 4096u
#define LINE_MAX_BYTES 127
#define ARRAY_LEN(x) (sizeof(x) / sizeof((x)[0]))
#define NO_FRAME UINT64_MAX
extern const char *firmware;
extern uint64_t direct_map;

void platform_init(uint64_t phys, uint64_t virt);
void traps_init(void);
void serial_send(char ch);
int platform_read(void);
void cpu_relax(void);
_Noreturn void halt(void);
_Noreturn void fault(uint64_t vector, uint64_t pc, uint64_t error);
_Noreturn void panic(const char *reason);
void put(char ch);
void say(const char *s);
void line(const char *s);
void number(uint64_t n);
void hex(uint64_t n);
void display_init(struct limine_framebuffer *fb);
void display_put(char ch);
void display_clear(void);
void display_color(uint32_t color);
void display_cursor(bool on);
void console_clear(void);
void *memcpy(void *dest, const void *src, size_t n);
void *memset(void *dest, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
void *memmove(void *dest, const void *src, size_t n);
size_t length(const char *s);
bool equal(const char *a, const char *b);
bool copy_str(char *out, size_t capacity, const char *src);

bool memory_init(const struct limine_memmap_response *map);
uint64_t frame_take(void);
bool frame_return(uint64_t frame);
uint64_t usable_pages(void);
uint64_t free_pages(void);
bool memory_test(void);
_Noreturn void monitor(void);
#ifdef __x86_64__
void run_users(const char *);
#endif
#ifdef __x86_64__
void timer_init(void);
extern volatile uint64_t timer_ticks;
void idle_once(void);
#else
static inline void idle_once(void) {
    cpu_relax();
}
#endif
