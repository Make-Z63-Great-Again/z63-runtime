#ifndef Z63_CORE_UI_FB_H
#define Z63_CORE_UI_FB_H

/* XIP-safe C11 RGBA8888 overlay framebuffer primitives, 5x7 ASCII bitmap font,
 * and standalone Runtime Extension Menu panel renderer.
 *
 * Guarantees:
 * - Zero writable static/global state (.data / .bss / COMMON = 0 bytes)
 * - Zero dynamic memory allocation
 * - Strict bounds clipping on all pixel, line, rectangle, glyph, and panel draws
 */

#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define Z63_FONT_WIDTH    5u
#define Z63_FONT_HEIGHT   7u
#define Z63_FONT_ADVANCE  6u
#define Z63_FONT_LINE_H   9u

/* Pack 8-bit R, G, B, A components into a 32-bit color value (0xRRGGBBAA). */
uint32_t z63_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a);

/* Read back a packed 0xRRGGBBAA pixel at (x, y), or 0 if out of bounds / invalid fb. */
uint32_t z63_fb_get_pixel(const z63_fb_info_t *fb, int32_t x, int32_t y);

/* Fill the entire framebuffer directly with an exact RGBA8888 value (no blending). */
void z63_fb_clear(const z63_fb_info_t *fb, uint32_t rgba);

/* Alpha-composite a single pixel at (x, y) over the existing framebuffer contents.
 * Out-of-bounds coordinates are safely clipped. */
void z63_fb_blend_pixel(const z63_fb_info_t *fb, int32_t x, int32_t y, uint32_t rgba);

/* Clipped horizontal & vertical lines (alpha-composited). */
void z63_fb_draw_hline(const z63_fb_info_t *fb, int32_t x, int32_t y, int32_t w, uint32_t rgba);
void z63_fb_draw_vline(const z63_fb_info_t *fb, int32_t x, int32_t y, int32_t h, uint32_t rgba);

/* Clipped filled and 1px-outlined rectangles (alpha-composited). */
void z63_fb_fill_rect(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    uint32_t rgba
);

void z63_fb_draw_rect(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    uint32_t rgba
);

/* Clipped arbitrary line using integer Bresenham traversal (alpha-composited). */
void z63_fb_draw_line(
    const z63_fb_info_t *fb,
    int32_t x0,
    int32_t y0,
    int32_t x1,
    int32_t y1,
    uint32_t rgba
);

/* Render a single printable ASCII character (0x20..0x7E) using the built-in 5x7 font.
 * Scale is clamped to 1..4. Out-of-range character codes render as '?'. */
void z63_fb_draw_char(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    char c,
    uint32_t rgba,
    uint32_t scale
);

/* Render a NUL-terminated ASCII string with '\n' line-wrap support (scale 1..4). */
void z63_fb_draw_text(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    const char *text,
    uint32_t rgba,
    uint32_t scale
);

/* Render the standalone dark translucent Runtime Extension Menu panel showing title,
 * registered menu items, active highlight bar, current option label/value, and footer hint. */
z63_status_t z63_fb_draw_menu_panel(
    const z63_fb_info_t *fb,
    const char *title,
    const z63_menu_item_t *items,
    size_t item_count,
    size_t selected_idx
);

#ifdef __cplusplus
}
#endif

#endif /* Z63_CORE_UI_FB_H */
