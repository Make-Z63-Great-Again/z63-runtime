#ifndef Z63_EXAMPLES_COMMON_ZMOD_DRAW_H
#define Z63_EXAMPLES_COMMON_ZMOD_DRAW_H

/* Header-only freestanding C11 RGBA8888 drawing, 5x7 ASCII bitmap font,
 * memory/string primitives, and integer/hex formatters for self-contained
 * AArch64 PIE .zmod v1 plugins.
 *
 * Guarantees:
 * - Zero external libc or runtime/ symbol dependencies (all helpers static inline)
 * - Safe under clang --target=aarch64-none-elf -O2 -fPIE -ffreestanding -fno-common
 *   and ld.lld -pie --no-undefined
 */

#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

#define ZMOD_FONT_WIDTH   5u
#define ZMOD_FONT_HEIGHT  7u
#define ZMOD_FONT_ADVANCE 6u
#define ZMOD_FONT_LINE_H  9u

/* Freestanding memory helpers with compiler barrier to prevent -O2 LoopIdiomRecognize
 * from emitting external memset/memcpy calls under -ffreestanding. */
static inline void zmod_memzero(void *dst, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    size_t i;
    if (d == NULL) {
        return;
    }
    for (i = 0u; i < n; i++) {
        d[i] = 0u;
        __asm__ volatile("" : : : "memory");
    }
}

static inline void zmod_memcpy(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    size_t i;
    if (d == NULL || s == NULL) {
        return;
    }
    for (i = 0u; i < n; i++) {
        d[i] = s[i];
        __asm__ volatile("" : : : "memory");
    }
}

/* Freestanding bounded string & formatting helpers */
static inline size_t zmod_strlen(const char *s)
{
    size_t n = 0u;
    if (s == NULL) {
        return 0u;
    }
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

static inline size_t zmod_str_len_bounded(const char *s, size_t max_len)
{
    size_t n = 0u;
    if (s == NULL) {
        return 0u;
    }
    while (n < max_len && s[n] != '\0') {
        n++;
    }
    return n;
}

static inline char zmod_ascii_tolower(char c)
{
    if (c >= 'A' && c <= 'Z') {
        return (char)(c + ('a' - 'A'));
    }
    return c;
}

static inline int zmod_strcmp(const char *a, const char *b)
{
    size_t i = 0u;
    if (a == b) {
        return 0;
    }
    if (a == NULL) {
        return -1;
    }
    if (b == NULL) {
        return 1;
    }
    while (a[i] != '\0' && b[i] != '\0') {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        i++;
    }
    if (a[i] == b[i]) {
        return 0;
    }
    return ((unsigned char)a[i] < (unsigned char)b[i]) ? -1 : 1;
}

static inline int zmod_strcasecmp_ascii(const char *a, const char *b)
{
    size_t i = 0u;
    if (a == b) {
        return 0;
    }
    if (a == NULL) {
        return -1;
    }
    if (b == NULL) {
        return 1;
    }
    while (a[i] != '\0' && b[i] != '\0') {
        unsigned char ca = (unsigned char)zmod_ascii_tolower(a[i]);
        unsigned char cb = (unsigned char)zmod_ascii_tolower(b[i]);
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        i++;
    }
    if (a[i] == b[i]) {
        return 0;
    }
    return ((unsigned char)zmod_ascii_tolower(a[i]) <
            (unsigned char)zmod_ascii_tolower(b[i])) ? -1 : 1;
}

static inline void zmod_strcpy_bounded(char *dst, size_t cap, const char *src)
{
    size_t i = 0u;
    if (dst == NULL || cap == 0u) {
        return;
    }
    if (src != NULL) {
        while (src[i] != '\0' && i + 1u < cap) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static inline size_t zmod_append_char(char *dst, size_t cap, size_t pos, char c)
{
    if (dst == NULL || cap == 0u) {
        return 0u;
    }
    if (pos + 1u < cap) {
        dst[pos++] = c;
    }
    dst[pos] = '\0';
    return pos;
}

static inline size_t zmod_append_str(char *dst, size_t cap, size_t pos, const char *src)
{
    size_t i = 0u;
    if (dst == NULL || cap == 0u) {
        return 0u;
    }
    if (src != NULL) {
        while (src[i] != '\0' && pos + 1u < cap) {
            dst[pos++] = src[i];
            i++;
        }
    }
    dst[pos] = '\0';
    return pos;
}

static inline size_t zmod_append_u64_dec(char *dst, size_t cap, size_t pos, uint64_t val)
{
    char rev[24];
    size_t n = 0u;
    if (dst == NULL || cap == 0u) {
        return 0u;
    }
    if (val == 0ULL) {
        rev[n++] = '0';
    } else {
        while (val > 0ULL && n < sizeof(rev)) {
            rev[n++] = (char)('0' + (unsigned)(val % 10ULL));
            val /= 10ULL;
        }
    }
    while (n > 0u && pos + 1u < cap) {
        dst[pos++] = rev[--n];
    }
    dst[pos] = '\0';
    return pos;
}

static inline size_t zmod_append_u64_hex(
    char *dst,
    size_t cap,
    size_t pos,
    uint64_t val,
    unsigned min_digits
)
{
    static const char hex_chars[16] = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'
    };
    char rev[16];
    unsigned n = 0u;

    if (dst == NULL || cap == 0u) {
        return 0u;
    }
    if (min_digits > 16u) {
        min_digits = 16u;
    }
    if (val == 0ULL && min_digits == 0u) {
        rev[n++] = '0';
    } else {
        while ((val > 0ULL || n < min_digits) && n < 16u) {
            rev[n++] = hex_chars[(unsigned)(val & 0xFULL)];
            val >>= 4u;
        }
    }
    while (n > 0u && pos + 1u < cap) {
        dst[pos++] = rev[--n];
    }
    dst[pos] = '\0';
    return pos;
}

static inline size_t zmod_format_bytes_hex(
    char *dst,
    size_t cap,
    const uint8_t *bytes,
    size_t count
)
{
    static const char hex_chars[16] = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'
    };
    size_t pos = 0u, i;

    if (dst == NULL || cap == 0u) {
        return 0u;
    }
    if (bytes == NULL) {
        dst[0] = '\0';
        return 0u;
    }
    for (i = 0u; i < count && pos + 2u < cap; i++) {
        uint8_t b = bytes[i];
        dst[pos++] = hex_chars[(b >> 4u) & 0x0Fu];
        dst[pos++] = hex_chars[b & 0x0Fu];
    }
    dst[pos] = '\0';
    return pos;
}

/* RGBA8888 framebuffer primitives */
static inline uint32_t zmod_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((uint32_t)r << 24u) |
           ((uint32_t)g << 16u) |
           ((uint32_t)b << 8u)  |
           (uint32_t)a;
}

static inline int zmod_fb_valid(const z63_fb_info_t *fb)
{
    if (fb == NULL || fb->pixels == NULL) {
        return 0;
    }
    if (fb->width == 0u || fb->height == 0u || fb->width > 16384u || fb->height > 16384u) {
        return 0;
    }
    if (fb->pixel_format != Z63_PIXFMT_RGBA8888) {
        return 0;
    }
    if (fb->stride_bytes < fb->width * 4u) {
        return 0;
    }
    return 1;
}

static inline void zmod_fb_blend_pixel(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    uint32_t rgba
)
{
    uint8_t *p;
    uint32_t sr, sg, sb, sa, inv_a;

    if (!zmod_fb_valid(fb)) {
        return;
    }
    if (x < 0 || y < 0 || (uint32_t)x >= fb->width || (uint32_t)y >= fb->height) {
        return;
    }
    sa = rgba & 0xFFu;
    if (sa == 0u) {
        return;
    }
    sr = (rgba >> 24u) & 0xFFu;
    sg = (rgba >> 16u) & 0xFFu;
    sb = (rgba >> 8u) & 0xFFu;
    p = fb->pixels + (size_t)y * fb->stride_bytes + (size_t)x * 4u;

    if (sa == 255u) {
        p[0] = (uint8_t)sr;
        p[1] = (uint8_t)sg;
        p[2] = (uint8_t)sb;
        p[3] = 255u;
        return;
    }

    inv_a = 255u - sa;
    p[0] = (uint8_t)((sr * sa + (uint32_t)p[0] * inv_a + 127u) / 255u);
    p[1] = (uint8_t)((sg * sa + (uint32_t)p[1] * inv_a + 127u) / 255u);
    p[2] = (uint8_t)((sb * sa + (uint32_t)p[2] * inv_a + 127u) / 255u);
    p[3] = (uint8_t)(sa + ((uint32_t)p[3] * inv_a + 127u) / 255u);
}

static inline void zmod_fb_draw_hline(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    int32_t w,
    uint32_t rgba
)
{
    int64_t x0, x1;
    int32_t cx;

    if (!zmod_fb_valid(fb) || w <= 0 || y < 0 || (uint32_t)y >= fb->height) {
        return;
    }
    x0 = (int64_t)x;
    x1 = x0 + (int64_t)w;
    if (x0 < 0) {
        x0 = 0;
    }
    if (x1 > (int64_t)fb->width) {
        x1 = (int64_t)fb->width;
    }
    for (cx = (int32_t)x0; cx < (int32_t)x1; cx++) {
        zmod_fb_blend_pixel(fb, cx, y, rgba);
    }
}

static inline void zmod_fb_draw_vline(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    int32_t h,
    uint32_t rgba
)
{
    int64_t y0, y1;
    int32_t cy;

    if (!zmod_fb_valid(fb) || h <= 0 || x < 0 || (uint32_t)x >= fb->width) {
        return;
    }
    y0 = (int64_t)y;
    y1 = y0 + (int64_t)h;
    if (y0 < 0) {
        y0 = 0;
    }
    if (y1 > (int64_t)fb->height) {
        y1 = (int64_t)fb->height;
    }
    for (cy = (int32_t)y0; cy < (int32_t)y1; cy++) {
        zmod_fb_blend_pixel(fb, x, cy, rgba);
    }
}

static inline void zmod_fb_fill_rect(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    uint32_t rgba
)
{
    int64_t x0, y0, x1, y1;
    int32_t cy, cw;

    if (!zmod_fb_valid(fb) || w <= 0 || h <= 0) {
        return;
    }
    x0 = (int64_t)x;
    y0 = (int64_t)y;
    x1 = x0 + (int64_t)w;
    y1 = y0 + (int64_t)h;

    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < 0) {
        y0 = 0;
    }
    if (x1 > (int64_t)fb->width) {
        x1 = (int64_t)fb->width;
    }
    if (y1 > (int64_t)fb->height) {
        y1 = (int64_t)fb->height;
    }
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    cw = (int32_t)(x1 - x0);
    for (cy = (int32_t)y0; cy < (int32_t)y1; cy++) {
        zmod_fb_draw_hline(fb, (int32_t)x0, cy, cw, rgba);
    }
}

static inline void zmod_fb_draw_rect(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    uint32_t rgba
)
{
    if (!zmod_fb_valid(fb) || w <= 0 || h <= 0) {
        return;
    }
    zmod_fb_draw_hline(fb, x, y, w, rgba);
    if (h > 1) {
        zmod_fb_draw_hline(fb, x, y + h - 1, w, rgba);
    }
    if (h > 2) {
        zmod_fb_draw_vline(fb, x, y + 1, h - 2, rgba);
        if (w > 1) {
            zmod_fb_draw_vline(fb, x + w - 1, y + 1, h - 2, rgba);
        }
    }
}

static inline void zmod_fb_draw_char(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    char c,
    uint32_t rgba,
    uint32_t scale
)
{
    static const uint8_t zmod_font5x7[95][5] = {
        { 0x00, 0x00, 0x00, 0x00, 0x00 }, /* 0x20 ' ' */
        { 0x00, 0x00, 0x5F, 0x00, 0x00 }, /* 0x21 '!' */
        { 0x00, 0x07, 0x00, 0x07, 0x00 }, /* 0x22 '"' */
        { 0x14, 0x7F, 0x14, 0x7F, 0x14 }, /* 0x23 '#' */
        { 0x24, 0x2A, 0x7F, 0x2A, 0x12 }, /* 0x24 '$' */
        { 0x23, 0x13, 0x08, 0x64, 0x62 }, /* 0x25 '%' */
        { 0x36, 0x49, 0x55, 0x22, 0x50 }, /* 0x26 '&' */
        { 0x00, 0x05, 0x03, 0x00, 0x00 }, /* 0x27 '\'' */
        { 0x00, 0x1C, 0x22, 0x41, 0x00 }, /* 0x28 '(' */
        { 0x00, 0x41, 0x22, 0x1C, 0x00 }, /* 0x29 ')' */
        { 0x14, 0x08, 0x3E, 0x08, 0x14 }, /* 0x2A '*' */
        { 0x08, 0x08, 0x3E, 0x08, 0x08 }, /* 0x2B '+' */
        { 0x00, 0x50, 0x30, 0x00, 0x00 }, /* 0x2C ',' */
        { 0x08, 0x08, 0x08, 0x08, 0x08 }, /* 0x2D '-' */
        { 0x00, 0x60, 0x60, 0x00, 0x00 }, /* 0x2E '.' */
        { 0x20, 0x10, 0x08, 0x04, 0x02 }, /* 0x2F '/' */
        { 0x3E, 0x51, 0x49, 0x45, 0x3E }, /* 0x30 '0' */
        { 0x00, 0x42, 0x7F, 0x40, 0x00 }, /* 0x31 '1' */
        { 0x42, 0x61, 0x51, 0x49, 0x46 }, /* 0x32 '2' */
        { 0x21, 0x41, 0x45, 0x4B, 0x31 }, /* 0x33 '3' */
        { 0x18, 0x14, 0x12, 0x7F, 0x10 }, /* 0x34 '4' */
        { 0x27, 0x45, 0x45, 0x45, 0x39 }, /* 0x35 '5' */
        { 0x3C, 0x4A, 0x49, 0x49, 0x30 }, /* 0x36 '6' */
        { 0x01, 0x71, 0x09, 0x05, 0x03 }, /* 0x37 '7' */
        { 0x36, 0x49, 0x49, 0x49, 0x36 }, /* 0x38 '8' */
        { 0x06, 0x49, 0x49, 0x29, 0x1E }, /* 0x39 '9' */
        { 0x00, 0x36, 0x36, 0x00, 0x00 }, /* 0x3A ':' */
        { 0x00, 0x56, 0x36, 0x00, 0x00 }, /* 0x3B ';' */
        { 0x08, 0x14, 0x22, 0x41, 0x00 }, /* 0x3C '<' */
        { 0x14, 0x14, 0x14, 0x14, 0x14 }, /* 0x3D '=' */
        { 0x00, 0x41, 0x22, 0x14, 0x08 }, /* 0x3E '>' */
        { 0x02, 0x01, 0x51, 0x09, 0x06 }, /* 0x3F '?' */
        { 0x32, 0x49, 0x79, 0x41, 0x3E }, /* 0x40 '@' */
        { 0x7E, 0x11, 0x11, 0x11, 0x7E }, /* 0x41 'A' */
        { 0x7F, 0x49, 0x49, 0x49, 0x36 }, /* 0x42 'B' */
        { 0x3E, 0x41, 0x41, 0x41, 0x22 }, /* 0x43 'C' */
        { 0x7F, 0x41, 0x41, 0x22, 0x1C }, /* 0x44 'D' */
        { 0x7F, 0x49, 0x49, 0x49, 0x41 }, /* 0x45 'E' */
        { 0x7F, 0x09, 0x09, 0x09, 0x01 }, /* 0x46 'F' */
        { 0x3E, 0x41, 0x49, 0x49, 0x7A }, /* 0x47 'G' */
        { 0x7F, 0x08, 0x08, 0x08, 0x7F }, /* 0x48 'H' */
        { 0x00, 0x41, 0x7F, 0x41, 0x00 }, /* 0x49 'I' */
        { 0x20, 0x40, 0x41, 0x3F, 0x01 }, /* 0x4A 'J' */
        { 0x7F, 0x08, 0x14, 0x22, 0x41 }, /* 0x4B 'K' */
        { 0x7F, 0x40, 0x40, 0x40, 0x40 }, /* 0x4C 'L' */
        { 0x7F, 0x02, 0x0C, 0x02, 0x7F }, /* 0x4D 'M' */
        { 0x7F, 0x04, 0x08, 0x10, 0x7F }, /* 0x4E 'N' */
        { 0x3E, 0x41, 0x41, 0x41, 0x3E }, /* 0x4F 'O' */
        { 0x7F, 0x09, 0x09, 0x09, 0x06 }, /* 0x50 'P' */
        { 0x3E, 0x41, 0x51, 0x21, 0x5E }, /* 0x51 'Q' */
        { 0x7F, 0x09, 0x19, 0x29, 0x46 }, /* 0x52 'R' */
        { 0x46, 0x49, 0x49, 0x49, 0x31 }, /* 0x53 'S' */
        { 0x01, 0x01, 0x7F, 0x01, 0x01 }, /* 0x54 'T' */
        { 0x3F, 0x40, 0x40, 0x40, 0x3F }, /* 0x55 'U' */
        { 0x1F, 0x20, 0x40, 0x20, 0x1F }, /* 0x56 'V' */
        { 0x3F, 0x40, 0x38, 0x40, 0x3F }, /* 0x57 'W' */
        { 0x63, 0x14, 0x08, 0x14, 0x63 }, /* 0x58 'X' */
        { 0x07, 0x08, 0x70, 0x08, 0x07 }, /* 0x59 'Y' */
        { 0x61, 0x51, 0x49, 0x45, 0x43 }, /* 0x5A 'Z' */
        { 0x00, 0x7F, 0x41, 0x41, 0x00 }, /* 0x5B '[' */
        { 0x02, 0x04, 0x08, 0x10, 0x20 }, /* 0x5C '\\' */
        { 0x00, 0x41, 0x41, 0x7F, 0x00 }, /* 0x5D ']' */
        { 0x04, 0x02, 0x01, 0x02, 0x04 }, /* 0x5E '^' */
        { 0x40, 0x40, 0x40, 0x40, 0x40 }, /* 0x5F '_' */
        { 0x00, 0x01, 0x02, 0x04, 0x00 }, /* 0x60 '`' */
        { 0x20, 0x54, 0x54, 0x54, 0x78 }, /* 0x61 'a' */
        { 0x7F, 0x48, 0x44, 0x44, 0x38 }, /* 0x62 'b' */
        { 0x38, 0x44, 0x44, 0x44, 0x20 }, /* 0x63 'c' */
        { 0x38, 0x44, 0x44, 0x48, 0x7F }, /* 0x64 'd' */
        { 0x38, 0x54, 0x54, 0x54, 0x18 }, /* 0x65 'e' */
        { 0x08, 0x7E, 0x09, 0x01, 0x02 }, /* 0x66 'f' */
        { 0x0C, 0x52, 0x52, 0x52, 0x3E }, /* 0x67 'g' */
        { 0x7F, 0x08, 0x04, 0x04, 0x78 }, /* 0x68 'h' */
        { 0x00, 0x44, 0x7D, 0x40, 0x00 }, /* 0x69 'i' */
        { 0x20, 0x40, 0x44, 0x3D, 0x00 }, /* 0x6A 'j' */
        { 0x7F, 0x10, 0x28, 0x44, 0x00 }, /* 0x6B 'k' */
        { 0x00, 0x41, 0x7F, 0x40, 0x00 }, /* 0x6C 'l' */
        { 0x7C, 0x04, 0x18, 0x04, 0x78 }, /* 0x6D 'm' */
        { 0x7C, 0x08, 0x04, 0x04, 0x78 }, /* 0x6E 'n' */
        { 0x38, 0x44, 0x44, 0x44, 0x38 }, /* 0x6F 'o' */
        { 0x7C, 0x14, 0x14, 0x14, 0x08 }, /* 0x70 'p' */
        { 0x08, 0x14, 0x14, 0x18, 0x7C }, /* 0x71 'q' */
        { 0x7C, 0x08, 0x04, 0x04, 0x08 }, /* 0x72 'r' */
        { 0x48, 0x54, 0x54, 0x54, 0x20 }, /* 0x73 's' */
        { 0x04, 0x3F, 0x44, 0x40, 0x20 }, /* 0x74 't' */
        { 0x3C, 0x40, 0x40, 0x20, 0x7C }, /* 0x75 'u' */
        { 0x1C, 0x20, 0x40, 0x20, 0x1C }, /* 0x76 'v' */
        { 0x3C, 0x40, 0x30, 0x40, 0x3C }, /* 0x77 'w' */
        { 0x44, 0x28, 0x10, 0x28, 0x44 }, /* 0x78 'x' */
        { 0x0C, 0x50, 0x50, 0x50, 0x3C }, /* 0x79 'y' */
        { 0x44, 0x64, 0x54, 0x4C, 0x44 }, /* 0x7A 'z' */
        { 0x00, 0x08, 0x36, 0x41, 0x00 }, /* 0x7B '{' */
        { 0x00, 0x00, 0x7F, 0x00, 0x00 }, /* 0x7C '|' */
        { 0x00, 0x41, 0x36, 0x08, 0x00 }, /* 0x7D '}' */
        { 0x08, 0x04, 0x08, 0x10, 0x08 }  /* 0x7E '~' */
    };
    uint32_t uc, s, col, row;
    const uint8_t *glyph;

    if (!zmod_fb_valid(fb)) {
        return;
    }
    s = (scale < 1u) ? 1u : ((scale > 4u) ? 4u : scale);
    uc = (uint32_t)(unsigned char)c;
    if (uc < 0x20u || uc > 0x7Eu) {
        uc = 0x3Fu; /* '?' */
    }
    glyph = zmod_font5x7[uc - 0x20u];

    for (col = 0u; col < ZMOD_FONT_WIDTH; col++) {
        uint8_t bits = glyph[col];
        if (bits == 0u) {
            continue;
        }
        for (row = 0u; row < ZMOD_FONT_HEIGHT; row++) {
            if ((bits & (uint8_t)(1u << row)) != 0u) {
                int32_t px = x + (int32_t)(col * s);
                int32_t py = y + (int32_t)(row * s);
                if (s == 1u) {
                    zmod_fb_blend_pixel(fb, px, py, rgba);
                } else {
                    zmod_fb_fill_rect(fb, px, py, (int32_t)s, (int32_t)s, rgba);
                }
            }
        }
    }
}

static inline void zmod_fb_draw_text(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    const char *text,
    uint32_t rgba,
    uint32_t scale
)
{
    uint32_t s;
    int32_t cur_x, cur_y, adv_x, adv_y;
    size_t i;

    if (!zmod_fb_valid(fb) || text == NULL) {
        return;
    }
    s = (scale < 1u) ? 1u : ((scale > 4u) ? 4u : scale);
    cur_x = x;
    cur_y = y;
    adv_x = (int32_t)(ZMOD_FONT_ADVANCE * s);
    adv_y = (int32_t)(ZMOD_FONT_LINE_H * s);

    for (i = 0u; text[i] != '\0'; i++) {
        if (text[i] == '\n') {
            cur_x = x;
            cur_y += adv_y;
            continue;
        }
        if (text[i] == '\r') {
            continue;
        }
        zmod_fb_draw_char(fb, cur_x, cur_y, text[i], rgba, s);
        cur_x += adv_x;
    }
}

#endif /* Z63_EXAMPLES_COMMON_ZMOD_DRAW_H */
