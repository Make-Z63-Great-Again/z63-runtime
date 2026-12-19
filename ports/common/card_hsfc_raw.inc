/* DO_NOT_FLASH. QEMU-only HSFC DMA mailbox and fixed guest FATFS namespace. */
#if Z63_HSFC_RAW_QEMU
#include "target_profile.h"
#define HSFC_MMIO ((volatile uint64_t *)0x15488020ULL)
#define HSFC_MAGIC 0x48524601u

enum {
    HSFC_RAW_PLUS_JPEG = 0, HSFC_RAW_ONLY = 1,
    HSFC_COMP_HE_STAR = 3, HSFC_COMP_HE = 4,
    HSFC_RAW_COMPRESSION = 0x06000507, HSFC_PHOTO_AREA = 0x2024,
};

typedef struct {
    uint64_t y, uv, raw, result, jpeg[4];
    uint32_t width, height, y_stride, uv_stride, mode, format, grade, star;
} hsfc_diag_request_t;
_Static_assert(sizeof(hsfc_diag_request_t) == 96, "HSFC mailbox request");
_Static_assert(sizeof(z63_hsfc_diag_result_t) == 64, "HSFC mailbox result");

static int hsfc_diag_available(void)
{
    return diag_translate((uintptr_t)HSFC_MMIO, 0) == (uintptr_t)HSFC_MMIO &&
           HSFC_MMIO[0] == HSFC_MAGIC;
}

static z63_status_t hsfc_diag_shutter(uint32_t *sequence)
{
    if (!sequence) return Z63_ERR_INVALID;
    if (!hsfc_diag_available()) return Z63_ERR_UNSUPPORTED;
    *sequence = HSFC_MMIO[1];
    return Z63_OK;
}

static z63_status_t hsfc_diag_settings(z63_hsfc_diag_settings_t *out)
{
    if (!out) return Z63_ERR_INVALID;
    if (!hsfc_diag_available()) return Z63_ERR_UNSUPPORTED;
    if (!menu_active() || display_menu_open()) return Z63_ERR_UNAVAILABLE;

    uint32_t (*get)(uint32_t) = (uint32_t (*)(uint32_t))(uintptr_t)HSFC_PROP_GET;
    uint32_t mode = get(RELEASE_MODE), quality = get(QUALITY_TYPE);
    uint32_t compression = get(HSFC_RAW_COMPRESSION);
    uint32_t area = get(HSFC_PHOTO_AREA);
    uint32_t grade = get(QUALITY_GRADE), star = get(QUALITY_STAR);
    if ((mode != 3 && mode != 5 && mode != 6) ||
        (quality != HSFC_RAW_ONLY && quality != HSFC_RAW_PLUS_JPEG) ||
        (compression != HSFC_COMP_HE_STAR && compression != HSFC_COMP_HE))
        return Z63_ERR_UNSUPPORTED;
    *out = (z63_hsfc_diag_settings_t){
        .mode = mode, .raw_only = quality == HSFC_RAW_ONLY,
        .format = (mode != 5 && area == 1 ? 2u : 0u) | (compression == HSFC_COMP_HE_STAR),
        .jpeg_grade = grade < 3 ? grade : 0,
        .jpeg_star = star != 0,
    };
    return Z63_OK;
}

static z63_status_t hsfc_diag_encode(const z63_hsfc_diag_settings_t *settings,
                                     void *raw, void *const jpeg[4],
                                     z63_hsfc_diag_result_t *result)
{
    if (!hsfc_diag_available()) return Z63_ERR_UNSUPPORTED;
    if (!settings || !jpeg || display_menu_open()) return Z63_ERR_UNAVAILABLE;
    hsfc_diag_request_t req = {
        .raw = diag_ram(raw, Z63_HSFC_DIAG_RAW_CAP, 1),
        .result = diag_ram(result, sizeof(*result), 1),
        .mode = settings->mode, .format = settings->format,
        .grade = settings->jpeg_grade, .star = settings->jpeg_star,
    };
    uint64_t request = diag_ram(&req, sizeof(req), 0);
    if (!request || !req.raw || !req.result) return Z63_ERR_INVALID;
    for (unsigned i = 0; i < 4; ++i) {
        req.jpeg[i] = diag_ram(jpeg[i], z63_hsfc_diag_jpeg_capacity(i), 1);
        if (!req.jpeg[i]) return Z63_ERR_INVALID;
    }

    for (unsigned unit = 0; unit < 2; ++unit) {
        volatile uint32_t *r = (void *)(unit ? 0x15480000ULL : 0x15484000ULL);
        if ((r[0x1200/4] & 3) != 3 || (r[0x100/4] & 3) != 3 ||
            (r[0x200/4] & 31) != 4) continue;
        uint32_t size = r[0x208/4], ylo = r[0x210/4], yhi = r[0x214/4];
        uint32_t clo = r[0x230/4], chi = r[0x234/4];
        req.width = size & 65535;
        req.height = (size >> 16) & 16383;
        req.y_stride = r[0x250/4] & 65535;
        req.uv_stride = r[0x254/4] & 65535;
        req.y = diag_bus(ylo, yhi);
        req.uv = diag_bus(clo, chi);
        if (r[0x208/4] != size || r[0x210/4] != ylo || r[0x214/4] != yhi ||
            r[0x230/4] != clo || r[0x234/4] != chi) continue;
        __asm__ volatile("dsb sy" ::: "memory");
        HSFC_MMIO[3] = request;
        __asm__ volatile("dsb sy" ::: "memory");
        return HSFC_MMIO[2] == 1 ? Z63_OK : Z63_ERR_IO;
    }
    return Z63_ERR_UNAVAILABLE;
}

static int hsfc_diag_path(char path[40], uint32_t slot, uint32_t jpeg,
                          uint32_t temporary)
{
    if (!slot || slot > 9999 || jpeg > 1 || temporary > 1) return 0;
    string_copy(path, "A:\\DCIM\\100Z63HR\\Z63_0000", 39);
    for (unsigned i = 0; i < 4; ++i, slot /= 10)
        path[24 - i] = '0' + slot % 10;
    return string_copy(path + 25, temporary ? (jpeg ? ".TJ1" : ".TN1") :
                                             (jpeg ? ".JPG" : ".NEF"), 14);
}

static int32_t hsfc_diag_open(uint32_t slot, uint32_t jpeg, uint32_t temporary)
{
    char path[40];
    if (!hsfc_diag_path(path, slot, jpeg, temporary)) return Z63_ERR_INVALID;
    if (!hsfc_diag_available()) return Z63_ERR_UNSUPPORTED;
    if (temporary) {
        (void)MKDIR("A:\\DCIM");
        (void)MKDIR("A:\\DCIM\\100Z63HR");
    }
    return OPEN(path, temporary ? 0x301 : 0, 0);
}

static z63_status_t hsfc_diag_publish(uint32_t slot, uint32_t jpeg)
{
    char from[40], to[40];
    if (!hsfc_diag_path(from, slot, jpeg, 1) ||
        !hsfc_diag_path(to, slot, jpeg, 0)) return Z63_ERR_INVALID;
    if (!hsfc_diag_available()) return Z63_ERR_UNSUPPORTED;
    int32_t (*rename_file)(const char *, const char *) = (int32_t (*)(const char *, const char *))0x402e3980ULL;
    return rename_file(from, to) ? Z63_ERR_IO : Z63_OK;
}

static z63_status_t hsfc_diag_remove(uint32_t slot, uint32_t jpeg,
                                     uint32_t temporary)
{
    char path[40];
    if (!hsfc_diag_path(path, slot, jpeg, temporary)) return Z63_ERR_INVALID;
    if (!hsfc_diag_available()) return Z63_ERR_UNSUPPORTED;
    int32_t (*remove_file)(const char *) = (int32_t (*)(const char *))TARGET_CARD_REMOVE;
    return remove_file(path) ? Z63_ERR_IO : Z63_OK;
}
#endif
