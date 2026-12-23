/* C2.01 RAM HIF font-bank extension adapter (record id == 18).
 * Swaps the 24-entry HIF font pointer/length table pointers at 0xa0305f958
 * and 0xa0305f960 to RAM copies with slot [2] (Simplified Chinese) pointing
 * to NikonRuntime/data/font/cn_ext.hif loaded from card. Zero firmware code edits. */
#define FONT_PTRS_SLOT  0xa0305f958ULL
#define FONT_LENS_SLOT  0xa0305f960ULL
#define FONT_STOCK_PTRS 0x42e99c88ULL
#define FONT_STOCK_LENS 0x42e99d48ULL
#define FONT_BANK_COUNT 24u
#define FONT_CN_INDEX   2u
#define FONT_MIN_BYTES  0x4d7acu
#define FONT_MAX_BYTES  2097152u

struct font_ext_state {
    uint64_t ptrs[FONT_BANK_COUNT];
    uint32_t lens[FONT_BANK_COUNT];
    uint64_t orig_ptrs;
    uint64_t orig_lens;
    uint8_t *hif_buf;
    uint32_t hif_len;
    uint32_t active;
    uint32_t saved;
};

static uint32_t fe_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t fe_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int font_ext_validate_hif(const uint8_t *buf, uint32_t len)
{
    if (!buf || len < FONT_MIN_BYTES || len > FONT_MAX_BYTES) {
        return 0;
    }
    if (buf[0] != 'h' || buf[1] != 'i' || buf[2] != 'f' || buf[3] != 1u || buf[4] != 0u) {
        return 0;
    }
    if (fe_le16(buf + 0x1e) != 2048u) {
        return 0;
    }
    uint32_t cmap = fe_le32(buf + 0x28);
    uint32_t loc = fe_le32(buf + 0x2c);
    uint32_t data = fe_le32(buf + 0x30);
    uint32_t loc_end = fe_le32(buf + 0x3c);
    return cmap >= 0x40u && loc > cmap && loc_end > loc && data > loc_end && data < len;
}

static z63_status_t font_ext_load(font_ext_state_t *s)
{
    if (s->hif_buf) {
        return Z63_OK;
    }
    int32_t fd = f_open("NikonRuntime/data/font/cn_ext.hif", Z63_O_RDONLY);
    if (fd < 0) {
        return Z63_ERR_IO;
    }
    int64_t fsize = f_seek(fd, 0, Z63_SEEK_END);
    if (fsize < (int64_t)FONT_MIN_BYTES || fsize > (int64_t)FONT_MAX_BYTES ||
        f_seek(fd, 0, Z63_SEEK_SET) != 0) {
        (void)f_close(fd);
        return Z63_ERR_INVALID;
    }
    uint8_t *buf = ALLOC((uint32_t)fsize, 0);
    if (!buf) {
        (void)f_close(fd);
        return Z63_ERR_NOMEM;
    }
    uint32_t got = 0;
    while (got < (uint32_t)fsize) {
        int32_t n = f_read(fd, buf + got, (uint32_t)fsize - got);
        if (n <= 0) {
            break;
        }
        got += (uint32_t)n;
    }
    (void)f_close(fd);
    if (got != (uint32_t)fsize || !font_ext_validate_hif(buf, got)) {
        FREE(buf);
        return Z63_ERR_INVALID;
    }
    s->hif_buf = buf;
    s->hif_len = got;
    return Z63_OK;
}

z63_status_t font_ext_apply(uint32_t enable)
{
    font_ext_state_t *s = STATE->font_ext;
    if (!s) {
        s = service_alloc(sizeof(*s), 64u);
        if (!s) {
            return Z63_ERR_NOMEM;
        }
        memset(s, 0, sizeof(*s));
        STATE->font_ext = s;
    }
    if (!s->saved) {
        uint64_t cur_ptrs = *(volatile uint64_t *)FONT_PTRS_SLOT;
        uint64_t cur_lens = *(volatile uint64_t *)FONT_LENS_SLOT;
        if (cur_ptrs != FONT_STOCK_PTRS || cur_lens != FONT_STOCK_LENS) {
            return Z63_ERR_UNSUPPORTED;
        }
        s->orig_ptrs = cur_ptrs;
        s->orig_lens = cur_lens;
        for (uint32_t i = 0; i < FONT_BANK_COUNT; i++) {
            s->ptrs[i] = ((const uint64_t *)(uintptr_t)cur_ptrs)[i];
            s->lens[i] = ((const uint32_t *)(uintptr_t)cur_lens)[i];
        }
        s->saved = 1u;
    }
    if (!enable) {
        __asm__ volatile("dsb sy" ::: "memory");
        *(volatile uint64_t *)FONT_PTRS_SLOT = s->orig_ptrs;
        *(volatile uint64_t *)FONT_LENS_SLOT = s->orig_lens;
        __asm__ volatile("dsb sy" ::: "memory");
        s->active = 0u;
        return Z63_OK;
    }
    z63_status_t rc = font_ext_load(s);
    if (rc != Z63_OK) {
        return rc;
    }
    s->ptrs[FONT_CN_INDEX] = (uint64_t)(uintptr_t)s->hif_buf;
    s->lens[FONT_CN_INDEX] = s->hif_len;
    __asm__ volatile("dsb sy" ::: "memory");
    *(volatile uint64_t *)FONT_PTRS_SLOT = (uint64_t)(uintptr_t)s->ptrs;
    *(volatile uint64_t *)FONT_LENS_SLOT = (uint64_t)(uintptr_t)s->lens;
    __asm__ volatile("dsb sy" ::: "memory");
    s->active = 1u;
    return Z63_OK;
}

static void font_ext_restore(void)
{
    if (*(volatile uint64_t *)FONT_PTRS_SLOT != FONT_STOCK_PTRS ||
        *(volatile uint64_t *)FONT_LENS_SLOT != FONT_STOCK_LENS) {
        __asm__ volatile("dsb sy" ::: "memory");
        *(volatile uint64_t *)FONT_PTRS_SLOT = FONT_STOCK_PTRS;
        *(volatile uint64_t *)FONT_LENS_SLOT = FONT_STOCK_LENS;
        __asm__ volatile("dsb sy" ::: "memory");
    }
    if (STATE->magic == 0x53565250 && STATE->font_ext && ram_ptr_ok(STATE->font_ext)) {
        STATE->font_ext->active = 0u;
    }
}

static z63_status_t font_ext_write(const void *expected, const void *next, size_t n)
{
    if (n != 4u) {
        return Z63_ERR_INVALID;
    }
    uint32_t want = 0, val = 0;
    memcpy(&want, expected, 4u);
    memcpy(&val, next, 4u);
    uint32_t cur = STATE->font_ext ? STATE->font_ext->active : 0u;
    if (want != cur) {
        return Z63_ERR_MISMATCH;
    }
    if (val > 1u) {
        return Z63_ERR_INVALID;
    }
    return font_ext_apply(val);
}
