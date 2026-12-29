#include <stddef.h>
#include <stdint.h>

void *memcpy(void *restrict dst, const void *restrict src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n-- != 0U) *d++ = *s++;
    return dst;
}

void *memset(void *dst, int value, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    while (n-- != 0U) *d++ = (unsigned char)value;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if ((uintptr_t)d < (uintptr_t)s) {
        while (n-- != 0U) *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n-- != 0U) *--d = *--s;
    }
    return dst;
}

int memcmp(const void *lhs, const void *rhs, size_t n) {
    const unsigned char *a = (const unsigned char *)lhs;
    const unsigned char *b = (const unsigned char *)rhs;
    for (; n != 0U; --n, ++a, ++b) {
        if (*a != *b) return (*a < *b) ? -1 : 1;
    }
    return 0;
}

size_t strlen(const char *s) {
    size_t n = 0U;
    while (s[n] != '\0') ++n;
    return n;
}
