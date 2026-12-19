#include "ui_fb.h"

/* Compact 5x7 printable ASCII (0x20..0x7E) column bitmap font.
 * Each glyph has 5 columns (left-to-right); bit 0 is the top row, bit 6 is the bottom row.
 * Placed in .rodata (static const) for 100% XIP compliance. */
static const uint8_t z63_font5x7[95][5] = {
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

static int fb_valid(const z63_fb_info_t *fb)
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

static size_t str_len_bounded(const char *s, size_t max_len)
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

uint32_t z63_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((uint32_t)r << 24u) |
           ((uint32_t)g << 16u) |
           ((uint32_t)b << 8u)  |
           (uint32_t)a;
}

uint32_t z63_fb_get_pixel(const z63_fb_info_t *fb, int32_t x, int32_t y)
{
    const uint8_t *p;

    if (!fb_valid(fb)) {
        return 0u;
    }
    if (x < 0 || y < 0 || (uint32_t)x >= fb->width || (uint32_t)y >= fb->height) {
        return 0u;
    }
    p = fb->pixels + (size_t)y * fb->stride_bytes + (size_t)x * 4u;
    return z63_rgba(p[0], p[1], p[2], p[3]);
}

void z63_fb_clear(const z63_fb_info_t *fb, uint32_t rgba)
{
    uint8_t r, g, b, a;
    uint32_t x, y;

    if (!fb_valid(fb)) {
        return;
    }
    r = (uint8_t)(rgba >> 24u);
    g = (uint8_t)(rgba >> 16u);
    b = (uint8_t)(rgba >> 8u);
    a = (uint8_t)rgba;

    for (y = 0u; y < fb->height; y++) {
        uint8_t *row = fb->pixels + (size_t)y * fb->stride_bytes;
        for (x = 0u; x < fb->width; x++) {
            row[0] = r;
            row[1] = g;
            row[2] = b;
            row[3] = a;
            row += 4u;
        }
    }
}

void z63_fb_blend_pixel(const z63_fb_info_t *fb, int32_t x, int32_t y, uint32_t rgba)
{
    uint8_t *p;
    uint32_t sr, sg, sb, sa, inv_a;

    if (!fb_valid(fb)) {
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

void z63_fb_draw_hline(const z63_fb_info_t *fb, int32_t x, int32_t y, int32_t w, uint32_t rgba)
{
    int64_t x0, x1;
    int32_t cx;

    if (!fb_valid(fb) || w <= 0 || y < 0 || (uint32_t)y >= fb->height) {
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
        z63_fb_blend_pixel(fb, cx, y, rgba);
    }
}

void z63_fb_draw_vline(const z63_fb_info_t *fb, int32_t x, int32_t y, int32_t h, uint32_t rgba)
{
    int64_t y0, y1;
    int32_t cy;

    if (!fb_valid(fb) || h <= 0 || x < 0 || (uint32_t)x >= fb->width) {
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
        z63_fb_blend_pixel(fb, x, cy, rgba);
    }
}

void z63_fb_fill_rect(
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

    if (!fb_valid(fb) || w <= 0 || h <= 0) {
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
        z63_fb_draw_hline(fb, (int32_t)x0, cy, cw, rgba);
    }
}

void z63_fb_draw_rect(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    uint32_t rgba
)
{
    if (!fb_valid(fb) || w <= 0 || h <= 0) {
        return;
    }
    z63_fb_draw_hline(fb, x, y, w, rgba);
    if (h > 1) {
        z63_fb_draw_hline(fb, x, y + h - 1, w, rgba);
    }
    if (h > 2) {
        z63_fb_draw_vline(fb, x, y + 1, h - 2, rgba);
        if (w > 1) {
            z63_fb_draw_vline(fb, x + w - 1, y + 1, h - 2, rgba);
        }
    }
}

void z63_fb_draw_line(
    const z63_fb_info_t *fb,
    int32_t x0,
    int32_t y0,
    int32_t x1,
    int32_t y1,
    uint32_t rgba
)
{
    int64_t cx0, cy0, cx1, cy1;
    int64_t dx, sx, dy, sy, err, e2;

    if (!fb_valid(fb)) {
        return;
    }
    cx0 = (int64_t)x0;
    cy0 = (int64_t)y0;
    cx1 = (int64_t)x1;
    cy1 = (int64_t)y1;

    dx = (cx1 >= cx0) ? (cx1 - cx0) : (cx0 - cx1);
    sx = (cx0 < cx1) ? 1 : -1;
    dy = (cy1 >= cy0) ? -(cy1 - cy0) : -(cy0 - cy1);
    sy = (cy0 < cy1) ? 1 : -1;
    err = dx + dy;

    for (;;) {
        if (cx0 >= 0 && cy0 >= 0 &&
            cx0 < (int64_t)fb->width && cy0 < (int64_t)fb->height) {
            z63_fb_blend_pixel(fb, (int32_t)cx0, (int32_t)cy0, rgba);
        }
        if (cx0 == cx1 && cy0 == cy1) {
            break;
        }
        e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            cx0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            cy0 += sy;
        }
    }
}

void z63_fb_draw_char(
    const z63_fb_info_t *fb,
    int32_t x,
    int32_t y,
    char c,
    uint32_t rgba,
    uint32_t scale
)
{
    uint32_t uc, s, col, row;
    const uint8_t *glyph;

    if (!fb_valid(fb)) {
        return;
    }
    s = (scale < 1u) ? 1u : ((scale > 4u) ? 4u : scale);
    uc = (uint32_t)(unsigned char)c;
    if (uc < 0x20u || uc > 0x7Eu) {
        uc = 0x3Fu; /* '?' */
    }
    glyph = z63_font5x7[uc - 0x20u];

    for (col = 0u; col < Z63_FONT_WIDTH; col++) {
        uint8_t bits = glyph[col];
        if (bits == 0u) {
            continue;
        }
        for (row = 0u; row < Z63_FONT_HEIGHT; row++) {
            if ((bits & (uint8_t)(1u << row)) != 0u) {
                int32_t px = x + (int32_t)(col * s);
                int32_t py = y + (int32_t)(row * s);
                if (s == 1u) {
                    z63_fb_blend_pixel(fb, px, py, rgba);
                } else {
                    z63_fb_fill_rect(fb, px, py, (int32_t)s, (int32_t)s, rgba);
                }
            }
        }
    }
}

void z63_fb_draw_text(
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

    if (!fb_valid(fb) || text == NULL) {
        return;
    }
    s = (scale < 1u) ? 1u : ((scale > 4u) ? 4u : scale);
    cur_x = x;
    cur_y = y;
    adv_x = (int32_t)(Z63_FONT_ADVANCE * s);
    adv_y = (int32_t)(Z63_FONT_LINE_H * s);

    for (i = 0u; text[i] != '\0'; i++) {
        if (text[i] == '\n') {
            cur_x = x;
            cur_y += adv_y;
            continue;
        }
        if (text[i] == '\r') {
            continue;
        }
        z63_fb_draw_char(fb, cur_x, cur_y, text[i], rgba, s);
        cur_x += adv_x;
    }
}

static void format_bracketed_value(
    const z63_menu_item_t *item,
    char *out_buf,
    size_t out_cap
)
{
    const char *src = NULL;
    char num_tmp[16];
    size_t pos = 0u, i;

    if (out_cap == 0u) {
        return;
    }
    if (item->option_count == 0u) {
        src = "[ACTION]";
        while (src[pos] != '\0' && pos + 1u < out_cap) {
            out_buf[pos] = src[pos];
            pos++;
        }
        out_buf[pos] = '\0';
        return;
    }

    if (item->option_labels != NULL &&
        item->current_value < item->option_count &&
        item->option_labels[item->current_value] != NULL) {
        src = item->option_labels[item->current_value];
    } else {
        uint32_t v = item->current_value;
        size_t d = 0u;
        char rev[12];
        if (v == 0u) {
            rev[d++] = '0';
        } else {
            while (v > 0u && d < sizeof(rev)) {
                rev[d++] = (char)('0' + (v % 10u));
                v /= 10u;
            }
        }
        for (i = 0u; i < d; i++) {
            num_tmp[i] = rev[d - 1u - i];
        }
        num_tmp[d] = '\0';
        src = num_tmp;
    }

    if (pos + 2u < out_cap) {
        out_buf[pos++] = '<';
        out_buf[pos++] = ' ';
    }
    for (i = 0u; src[i] != '\0' && pos + 3u < out_cap; i++) {
        out_buf[pos++] = src[i];
    }
    if (pos + 2u < out_cap) {
        out_buf[pos++] = ' ';
        out_buf[pos++] = '>';
    }
    out_buf[pos] = '\0';
}

z63_status_t z63_fb_draw_menu_panel(
    const z63_fb_info_t *fb,
    const char *title,
    const z63_menu_item_t *items,
    size_t item_count,
    size_t selected_idx
)
{
    int32_t margin_x, margin_y, panel_w, panel_h;
    int32_t header_h, footer_h, row_h, row_y;
    uint32_t title_scale, item_scale;
    uint32_t col_bg, col_header, col_footer, col_border, col_accent;
    uint32_t col_text, col_text_dim, col_sel_bg, col_sel_fg;
    const char *hdr_title;
    size_t i;

    if (!fb_valid(fb)) {
        return Z63_ERR_INVALID;
    }
    if (item_count > 0u && items == NULL) {
        return Z63_ERR_INVALID;
    }

    margin_x = (fb->width >= 160u) ? (int32_t)(fb->width / 16u) : 2;
    margin_y = (fb->height >= 120u) ? (int32_t)(fb->height / 14u) : 2;
    panel_w = (int32_t)fb->width - 2 * margin_x;
    panel_h = (int32_t)fb->height - 2 * margin_y;
    if (panel_w < 32 || panel_h < 24) {
        margin_x = 0;
        margin_y = 0;
        panel_w = (int32_t)fb->width;
        panel_h = (int32_t)fb->height;
    }

    title_scale = (fb->width >= 480u && fb->height >= 240u) ? 2u : 1u;
    item_scale  = (fb->width >= 480u && fb->height >= 240u) ? 2u : 1u;
    header_h    = (title_scale == 2u) ? 34 : 18;
    footer_h    = 20;
    row_h       = (item_scale == 2u) ? 28 : 14;

    col_bg       = z63_rgba(18u, 22u, 28u, 228u);
    col_header   = z63_rgba(28u, 34u, 44u, 242u);
    col_footer   = z63_rgba(14u, 17u, 22u, 242u);
    col_border   = z63_rgba(92u, 104u, 122u, 255u);
    col_accent   = z63_rgba(245u, 188u, 36u, 255u);
    col_text     = z63_rgba(236u, 240u, 245u, 255u);
    col_text_dim = z63_rgba(164u, 176u, 192u, 255u);
    col_sel_bg   = z63_rgba(245u, 188u, 36u, 235u);
    col_sel_fg   = z63_rgba(16u, 18u, 22u, 255u);

    /* Main translucent panel & outer frame */
    z63_fb_fill_rect(fb, margin_x, margin_y, panel_w, panel_h, col_bg);
    z63_fb_fill_rect(fb, margin_x, margin_y, panel_w, header_h, col_header);
    z63_fb_fill_rect(fb, margin_x, margin_y + panel_h - footer_h, panel_w, footer_h, col_footer);
    z63_fb_draw_rect(fb, margin_x, margin_y, panel_w, panel_h, col_border);
    z63_fb_fill_rect(fb, margin_x, margin_y + header_h - 2, panel_w, 2, col_accent);

    hdr_title = (title != NULL && title[0] != '\0') ? title : "Z6III RUNTIME EXTENSION MENU";
    z63_fb_draw_text(
        fb,
        margin_x + 12,
        margin_y + (header_h - (int32_t)(Z63_FONT_HEIGHT * title_scale)) / 2,
        hdr_title,
        col_accent,
        title_scale
    );

    row_y = margin_y + header_h + 8;
    for (i = 0u; i < item_count; i++) {
        char val_buf[36];
        const char *label = (items[i].label != NULL) ? items[i].label :
                            ((items[i].id != NULL) ? items[i].id : "ITEM");
        int is_sel = (i == selected_idx);
        uint32_t fg = is_sel ? col_sel_fg : col_text;
        uint32_t val_fg = is_sel ? col_sel_fg : col_accent;
        int32_t text_y = row_y + (row_h - (int32_t)(Z63_FONT_HEIGHT * item_scale)) / 2;
        size_t val_len;
        int32_t val_x;

        if (row_y + row_h > margin_y + panel_h - footer_h - 4) {
            break;
        }
        if (is_sel) {
            z63_fb_fill_rect(fb, margin_x + 6, row_y, panel_w - 12, row_h - 2, col_sel_bg);
            z63_fb_draw_text(fb, margin_x + 12, text_y, ">", col_sel_fg, item_scale);
        }

        z63_fb_draw_text(
            fb,
            margin_x + 12 + (int32_t)(Z63_FONT_ADVANCE * item_scale * 2u),
            text_y,
            label,
            fg,
            item_scale
        );

        format_bracketed_value(&items[i], val_buf, sizeof(val_buf));
        val_len = str_len_bounded(val_buf, sizeof(val_buf));
        val_x = margin_x + panel_w - 14 - (int32_t)(val_len * Z63_FONT_ADVANCE * item_scale);
        if (val_x < margin_x + panel_w / 2) {
            val_x = margin_x + panel_w / 2;
        }
        z63_fb_draw_text(fb, val_x, text_y, val_buf, val_fg, item_scale);

        row_y += row_h;
    }

    z63_fb_draw_hline(
        fb,
        margin_x + 1,
        margin_y + panel_h - footer_h,
        panel_w - 2,
        col_border
    );
    z63_fb_draw_text(
        fb,
        margin_x + 12,
        margin_y + panel_h - footer_h + (footer_h - (int32_t)Z63_FONT_HEIGHT) / 2,
        "UP/DN:SELECT   L/R/OK:ADJUST   MENU:CLOSE",
        col_text_dim,
        1u
    );

    return Z63_OK;
}
