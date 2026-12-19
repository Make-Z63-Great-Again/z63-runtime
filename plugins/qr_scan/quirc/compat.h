/* Freestanding adaptations. No allocator, libc or libm dependencies. */
#ifndef QR_COMPAT_H
#define QR_COMPAT_H
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <stdbool.h>
static inline void *qr_memset(void *p, int c, size_t n) {
    volatile uint8_t *d=p; while(n--) *d++=(uint8_t)c; return p;
}
static inline void *qr_memcpy(void *p,const void *s,size_t n) {
    volatile uint8_t *d=p; const uint8_t *a=s; while(n--) *d++=*a++; return p;
}
static inline void *qr_memmove(void *p,const void *s,size_t n) {
    volatile uint8_t *d=p; const uint8_t *a=s;
    if((uintptr_t)d<(uintptr_t)a) return qr_memcpy(p,s,n);
    while(n) { --n; d[n]=a[n]; } return p;
}
static inline int qr_abs(int x) {return x<0?-x:x;}
static inline double qr_sqrt(double x) {return __builtin_sqrt(x);}
/* Saturate malformed/degenerate homographies before float-to-int conversion. */
static inline double qr_rint(double x) {
    if(!(x>=-1000000.0 && x<=1000000.0)) return -1000000;
    return __builtin_rint(x);
}
static inline double qr_inverse(double x) {return x>1e-12 || x< -1e-12 ? 1.0/x : 0;}
#define memset qr_memset
#define memcpy qr_memcpy
#define memmove qr_memmove
#define abs qr_abs
#define sqrt qr_sqrt
#define rint qr_rint
#define fabs __builtin_fabs
#endif
