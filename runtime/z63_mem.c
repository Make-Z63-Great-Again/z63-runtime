#include "z63_mem.h"

#if (!defined(__STDC_HOSTED__) || __STDC_HOSTED__ == 0) && !defined(__APPLE__)
#if defined(__GNUC__) || defined(__clang__)
#define Z63_WEAK __attribute__((weak))
#define Z63_NO_LOOP_IDIOM __asm__ __volatile__("" ::: "memory")
#else
#define Z63_WEAK
#define Z63_NO_LOOP_IDIOM
#endif

Z63_WEAK void *memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) {
        *d++ = *s++;
        Z63_NO_LOOP_IDIOM;
    }
    return dst;
}

Z63_WEAK void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d < s || d >= s + n) {
        while (n--) {
            *d++ = *s++;
            Z63_NO_LOOP_IDIOM;
        }
    } else {
        d += n;
        s += n;
        while (n--) {
            *--d = *--s;
            Z63_NO_LOOP_IDIOM;
        }
    }
    return dst;
}

Z63_WEAK void *memset(void *s, int c, size_t n)
{
    unsigned char *p = (unsigned char *)s;
    unsigned char v = (unsigned char)c;
    while (n--) {
        *p++ = v;
        Z63_NO_LOOP_IDIOM;
    }
    return s;
}

Z63_WEAK int memcmp(const void *s1, const void *s2, size_t n)
{
    const unsigned char *a = (const unsigned char *)s1;
    const unsigned char *b = (const unsigned char *)s2;
    while (n--) {
        if (*a != *b) {
            return (int)*a - (int)*b;
        }
        a++;
        b++;
    }
    return 0;
}
#endif
