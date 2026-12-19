#ifndef Z63_CORE_MEM_H
#define Z63_CORE_MEM_H
/* Hosted builds use <string.h>; bare-metal freestanding builds without a libc sysroot
 * declare the 4 C11 freestanding memory primitives directly. */
#if defined(__has_include) && __has_include(<string.h>)
#include <string.h>
#else
#include <stddef.h>
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *s, int c, size_t n);
int memcmp(const void *s1, const void *s2, size_t n);
#endif

#endif /* Z63_CORE_MEM_H */
