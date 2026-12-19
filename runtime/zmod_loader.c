#include "zmod_loader.h"
#include "z63_mem.h"

#include "sha256.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32); }

typedef struct seg {
    uint32_t mem_off, file_off, file_sz, mem_sz, flags, align;
} seg_t;

static int is_pow2(uint32_t n) { return n != 0 && (n & (n - 1u)) == 0; }

static void parse_seg(const uint8_t *p, seg_t *s)
{
    s->mem_off = rd32(p);
    s->file_off = rd32(p + 4);
    s->file_sz = rd32(p + 8);
    s->mem_sz = rd32(p + 12);
    s->flags = rd32(p + 16);
    s->align = rd32(p + 20);
}

z63_zmod_err_t z63_zmod_validate(const uint8_t *blob, size_t len,
                                 const uint8_t *expected_fw_sha256,
                                 z63_zmod_info_t *info)
{
    static const uint8_t magic[8] = {'Z', '6', '3', 'M', 'O', 'D', 0, 0};
    uint16_t format_version, header_size, abi, isa, kind, seg_count;
    uint32_t reloc_count, total, image_size, entry, stack;
    uint64_t tables_end, reloc_off;
    uint8_t digest[Z63_SHA256_DIGEST_SIZE];
    seg_t segs[ZMOD_MAX_SEGMENTS];
    uint32_t i, j;
    unsigned k;

    if (blob == NULL) {
        return Z63_ZMOD_E_ARG;
    }
    if (len < ZMOD_HEADER_SIZE) {
        return Z63_ZMOD_E_TOO_SHORT;
    }
    if (len > ZMOD_MAX_FILE_SIZE) {
        return Z63_ZMOD_E_TOO_LARGE;
    }
    format_version = rd16(blob + 8);
    header_size = rd16(blob + 10);
    abi = rd16(blob + 12);
    isa = rd16(blob + 14);
    kind = rd16(blob + 16);
    seg_count = rd16(blob + 18);
    reloc_count = rd32(blob + 20);
    total = rd32(blob + 88);
    image_size = rd32(blob + 92);
    entry = rd32(blob + 96);
    stack = rd32(blob + 100);

    if (memcmp(blob, magic, 8) != 0) return Z63_ZMOD_E_MAGIC;
    if (format_version != ZMOD_FORMAT_VERSION) return Z63_ZMOD_E_FORMAT_VERSION;
    if (header_size != ZMOD_HEADER_SIZE) return Z63_ZMOD_E_HEADER_SIZE;
    if (abi < ZMOD_ABI_VERSION_1 || abi > ZMOD_ABI_VERSION_1) return Z63_ZMOD_E_ABI;
    if (isa != ZMOD_ISA_AARCH64) return Z63_ZMOD_E_ISA;
    if (kind != ZMOD_KIND_APP && kind != ZMOD_KIND_EXT) return Z63_ZMOD_E_KIND;
    if (seg_count < 1u || seg_count > ZMOD_MAX_SEGMENTS) return Z63_ZMOD_E_SEG_COUNT;
    if (reloc_count > ZMOD_MAX_RELOCS) return Z63_ZMOD_E_RELOC_COUNT;
    for (k = 0; k < 16; k++) {
        if (blob[112 + k] != 0) return Z63_ZMOD_E_RESERVED;
    }
    if ((size_t)total != len) return Z63_ZMOD_E_TOTAL_SIZE;
    if (image_size == 0 || image_size > ZMOD_MAX_IMAGE_SIZE) return Z63_ZMOD_E_IMAGE_SIZE;
    if (image_size % ZMOD_PAGE_SIZE != 0) return Z63_ZMOD_E_IMAGE_ALIGN;
    if (stack < ZMOD_MIN_STACK_SIZE || stack > ZMOD_MAX_STACK_SIZE) return Z63_ZMOD_E_STACK_BOUNDS;
    if (stack % ZMOD_PAGE_SIZE != 0) return Z63_ZMOD_E_STACK_ALIGN;

    if (expected_fw_sha256 != NULL && memcmp(blob + 24, expected_fw_sha256, 32) != 0) {
        return Z63_ZMOD_E_FW_MISMATCH;
    }

    z63_sha256(blob + ZMOD_HEADER_SIZE, len - ZMOD_HEADER_SIZE, digest);
    if (memcmp(digest, blob + 56, 32) != 0) return Z63_ZMOD_E_BODY_SHA;

    reloc_off = (uint64_t)ZMOD_HEADER_SIZE + (uint64_t)seg_count * 24u;
    tables_end = reloc_off + (uint64_t)reloc_count * 16u;
    if (tables_end > len) return Z63_ZMOD_E_TABLES_TRUNC;

    for (i = 0; i < seg_count; i++) {
        seg_t *s = &segs[i];
        uint64_t mend;
        parse_seg(blob + ZMOD_HEADER_SIZE + (size_t)i * 24u, s);
        mend = (uint64_t)s->mem_off + s->mem_sz;

        if (s->flags & ~ZMOD_SEG_VALID_MASK) return Z63_ZMOD_E_SEG_FLAGS;
        if ((s->flags & ZMOD_SEG_R) == 0) return Z63_ZMOD_E_SEG_NOT_READABLE;
        if ((s->flags & (ZMOD_SEG_W | ZMOD_SEG_X)) == (ZMOD_SEG_W | ZMOD_SEG_X)) return Z63_ZMOD_E_SEG_WX;
        if (!is_pow2(s->align) || s->align < ZMOD_PAGE_SIZE) return Z63_ZMOD_E_SEG_ALIGN;
        if (s->mem_off % s->align != 0) return Z63_ZMOD_E_SEG_MEM_ALIGN;
        if (s->mem_sz == 0 || s->file_sz > s->mem_sz) return Z63_ZMOD_E_SEG_SIZES;
        if (mend > image_size) return Z63_ZMOD_E_SEG_IMAGE_BOUNDS;

        for (j = 0; j < i; j++) {
            uint64_t pend = (uint64_t)segs[j].mem_off + segs[j].mem_sz;
            if (!(mend <= segs[j].mem_off || s->mem_off >= pend)) return Z63_ZMOD_E_SEG_MEM_OVERLAP;
        }
        for (j = 0; j < i; j++) {
            uint64_t a0 = s->mem_off / ZMOD_PAGE_SIZE;
            uint64_t a1 = (mend - 1u) / ZMOD_PAGE_SIZE;
            uint64_t b0 = segs[j].mem_off / ZMOD_PAGE_SIZE;
            uint64_t b1 = ((uint64_t)segs[j].mem_off + segs[j].mem_sz - 1u) / ZMOD_PAGE_SIZE;
            if (a0 <= b1 && b0 <= a1 && segs[j].flags != s->flags) return Z63_ZMOD_E_SEG_PAGE_PERM;
        }
        if (s->file_sz > 0) {
            uint64_t fend = (uint64_t)s->file_off + s->file_sz;
            if (s->file_off < tables_end || fend > len) return Z63_ZMOD_E_SEG_FILE_BOUNDS;
            for (j = 0; j < i; j++) {
                uint64_t pend;
                if (segs[j].file_sz == 0) continue;
                pend = (uint64_t)segs[j].file_off + segs[j].file_sz;
                if (!(fend <= segs[j].file_off || s->file_off >= pend)) return Z63_ZMOD_E_SEG_FILE_OVERLAP;
            }
        }
    }

    if (entry % 4u != 0) return Z63_ZMOD_E_ENTRY_ALIGN;
    {
        int ok = 0;
        for (i = 0; i < seg_count && !ok; i++) {
            uint64_t fend = (uint64_t)segs[i].mem_off + segs[i].file_sz;
            if ((segs[i].flags & ZMOD_SEG_X) && segs[i].mem_off <= entry && entry < fend &&
                (uint64_t)entry + 4u <= fend) {
                ok = 1;
            }
        }
        if (!ok) return Z63_ZMOD_E_ENTRY_RANGE;
    }

    for (i = 0; i < reloc_count; i++) {
        const uint8_t *r = blob + reloc_off + (size_t)i * 16u;
        uint32_t dest = rd32(r);
        uint32_t rtype = rd32(r + 4);
        uint64_t target = rd64(r + 8);
        int ok = 0;

        if (rtype != ZMOD_RELOC_RELATIVE64) return Z63_ZMOD_E_RELOC_TYPE;
        if (dest % 8u != 0) return Z63_ZMOD_E_RELOC_ALIGN;
        for (j = 0; j < i; j++) {
            if (rd32(blob + reloc_off + (size_t)j * 16u) == dest) return Z63_ZMOD_E_RELOC_DUP;
        }
        for (j = 0; j < seg_count; j++) {
            if ((segs[j].flags & ZMOD_SEG_W) && segs[j].mem_off <= dest &&
                (uint64_t)dest + 8u <= (uint64_t)segs[j].mem_off + segs[j].file_sz) {
                ok = 1;
            }
        }
        if (!ok) return Z63_ZMOD_E_RELOC_DEST;
        ok = 0;
        for (j = 0; j < seg_count; j++) {
            if (segs[j].mem_off <= target && target < (uint64_t)segs[j].mem_off + segs[j].mem_sz) ok = 1;
        }
        if (!ok) return Z63_ZMOD_E_RELOC_TARGET;
    }

    if (info != NULL) {
        info->abi_version = abi;
        info->kind = kind;
        info->segment_count = seg_count;
        info->reloc_count = reloc_count;
        info->total_file_size = total;
        info->loaded_image_size = image_size;
        info->entry_offset = entry;
        info->stack_size = stack;
        info->required_caps = rd64(blob + 104);
        for (i = 0; i < seg_count; ++i)
            info->segments[i] = (z63_zmod_segment_t){
                segs[i].mem_off, segs[i].mem_sz, segs[i].flags
            };
    }
    return Z63_ZMOD_OK;
}

z63_zmod_err_t z63_zmod_load(const uint8_t *blob, size_t len,
                             const uint8_t *expected_fw_sha256,
                             uint8_t *image, size_t image_cap,
                             z63_zmod_info_t *info)
{
    z63_zmod_info_t local;
    z63_zmod_err_t err;
    uint32_t i;
    uint64_t base;

    if (info == NULL) {
        info = &local;
    }
    err = z63_zmod_validate(blob, len, expected_fw_sha256, info);
    if (err != Z63_ZMOD_OK) {
        return err;
    }
    if (image == NULL || image_cap < info->loaded_image_size) {
        return Z63_ZMOD_E_IMAGE_BUF;
    }
    memset(image, 0, info->loaded_image_size);

    for (i = 0; i < info->segment_count; i++) {
        seg_t s;
        parse_seg(blob + ZMOD_HEADER_SIZE + (size_t)i * 24u, &s);
        if (s.file_sz > 0) {
            memcpy(image + s.mem_off, blob + s.file_off, s.file_sz);
        }
        /* BSS tail already zero from the memset above; make it explicit. */
        memset(image + s.mem_off + s.file_sz, 0, s.mem_sz - s.file_sz);
    }

    base = (uint64_t)(uintptr_t)image;
    for (i = 0; i < info->reloc_count; i++) {
        const uint8_t *r = blob + ZMOD_HEADER_SIZE + (size_t)info->segment_count * 24u + (size_t)i * 16u;
        uint32_t dest = rd32(r);
        uint64_t v = base + rd64(r + 8);
        unsigned b;
        for (b = 0; b < 8; b++) {
            image[dest + b] = (uint8_t)(v >> (8u * b));
        }
    }
    return Z63_ZMOD_OK;
}

const char *z63_zmod_err_name(z63_zmod_err_t err)
{
    /* One packed string (enum order). Walked, not indexed through a pointer table, so the
     * object has no relocated / writable data (XIP rule). */
    static const char names[] =
        "OK\0"
        "ARG\0"
        "TOO_SHORT\0"
        "TOO_LARGE\0"
        "MAGIC\0"
        "FORMAT_VERSION\0"
        "HEADER_SIZE\0"
        "ABI\0"
        "ISA\0"
        "KIND\0"
        "SEG_COUNT\0"
        "RELOC_COUNT\0"
        "RESERVED\0"
        "TOTAL_SIZE\0"
        "IMAGE_SIZE\0"
        "IMAGE_ALIGN\0"
        "STACK_BOUNDS\0"
        "STACK_ALIGN\0"
        "FW_MISMATCH\0"
        "BODY_SHA\0"
        "TABLES_TRUNC\0"
        "SEG_FLAGS\0"
        "SEG_NOT_READABLE\0"
        "SEG_WX\0"
        "SEG_ALIGN\0"
        "SEG_MEM_ALIGN\0"
        "SEG_SIZES\0"
        "SEG_IMAGE_BOUNDS\0"
        "SEG_MEM_OVERLAP\0"
        "SEG_PAGE_PERM\0"
        "SEG_FILE_BOUNDS\0"
        "SEG_FILE_OVERLAP\0"
        "ENTRY_ALIGN\0"
        "ENTRY_RANGE\0"
        "RELOC_TYPE\0"
        "RELOC_ALIGN\0"
        "RELOC_DUP\0"
        "RELOC_DEST\0"
        "RELOC_TARGET\0"
        "IMAGE_BUF\0";
    const char *p = names;
    unsigned n = (unsigned)err;
    if (err < 0 || err > Z63_ZMOD_E_IMAGE_BUF) {
        return "UNKNOWN";
    }
    while (n-- > 0) {
        while (*p++ != '\0') {
        }
    }
    return p;
}
