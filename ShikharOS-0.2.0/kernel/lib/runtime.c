#include "os.h"

void *memset(void *dest, int c, size_t n) {
    unsigned char *d = dest;
    for (size_t i = 0; i < n; i++)
        d[i] = (unsigned char)c;
    return dest;
}
void *memcpy(void *dest, const void *src, size_t n) {
    unsigned char *d = dest;
    const unsigned char *s = src;
    for (size_t i = 0; i < n; i++)
        d[i] = s[i];
    return dest;
}
void *memmove(void *dest, const void *src, size_t n) {
    if ((uintptr_t)dest <= (uintptr_t)src)
        return memcpy(dest, src, n);
    unsigned char *d = dest;
    const unsigned char *s = src;
    while (n) {
        --n;
        d[n] = s[n];
    }
    return dest;
}
int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = a, *y = b;
    for (size_t i = 0; i < n; i++)
        if (x[i] != y[i])
            return (int)x[i] - y[i];
    return 0;
}
size_t length(const char *s) {
    size_t i = 0;
    while (s[i])
        i++;
    return i;
}
bool equal(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
bool copy_str(char *out, size_t cap, const char *src) {
    size_t n = length(src);
    if (n >= cap)
        return false;
    memmove(out, src, n + 1);
    return true;
}
