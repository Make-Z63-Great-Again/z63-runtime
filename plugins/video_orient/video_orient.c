/* Clean-room Video Portrait Orientation Metadata Auto-Patcher (.zmod v1, ZMOD_KIND_EXT).
 *
 * Registers "video_orient.mode" ("Video Auto-Rotate") in the standalone runtime
 * extension menu, persists mode selection in NikonRuntime/data/video_orient/config.ini,
 * locks camera orientation at recording start (Z63_REC_IDLE -> Z63_REC_ACTIVE),
 * and patches the 36-byte ISO/IEC 14496-12 tkhd (v0/v1) 3x3 display matrix of
 * video ('vide') tracks in-place via api->media_pwrite_cas on Z63_REC_FINALIZED.
 */
#include "video_orient.h"

#define VO_FOURCC(a, b, c, d) ( \
    ((uint32_t)(uint8_t)(a) << 24u) | \
    ((uint32_t)(uint8_t)(b) << 16u) | \
    ((uint32_t)(uint8_t)(c) <<  8u) | \
    ((uint32_t)(uint8_t)(d))          \
)

#define VO_BOX_MOOV VO_FOURCC('m', 'o', 'o', 'v')
#define VO_BOX_TRAK VO_FOURCC('t', 'r', 'a', 'k')
#define VO_BOX_TKHD VO_FOURCC('t', 'k', 'h', 'd')
#define VO_BOX_MDIA VO_FOURCC('m', 'd', 'i', 'a')
#define VO_BOX_HDLR VO_FOURCC('h', 'd', 'l', 'r')
#define VO_HDL_VIDE VO_FOURCC('v', 'i', 'd', 'e')

typedef struct vo_log_entry {
    const char *tag;
    const char *msg;
} vo_log_entry_t;

enum {
    VO_LOG_INIT_OK = 0,
    VO_LOG_REC_LOCK = 1,
    VO_LOG_PATCH_OK = 2,
    VO_LOG_PATCH_SKIP_OFF = 3,
    VO_LOG_PATCH_NOOP = 4,
    VO_LOG_PATCH_FAIL = 5,
    VO_LOG_CFG_SAVED = 6
};

static const vo_log_entry_t s_log_messages[7] = {
    { "video_orient", "video_orient: initialized and menu registered" },
    { "video_orient", "video_orient: locked orientation at recording start" },
    { "video_orient", "video_orient: patched tkhd display matrix on video clip" },
    { "video_orient", "video_orient: mode OFF, skipped clip matrix patch" },
    { "video_orient", "video_orient: clip tkhd matrix already matches target" },
    { "video_orient", "video_orient: rejected malformed or mismatched clip" },
    { "video_orient", "video_orient: saved mode to NikonRuntime/data/video_orient/config.ini" }
};

static const char *const s_mode_option_labels[Z63_VORIENT_MODE_COUNT] = {
    "关闭",
    "自动 (录制开始时锁定)",
    "强制顺时针 90 度",
    "强制逆时针 90 度",
    "强制旋转 180 度"
};

static z63_video_orient_state_t s_global_state;

/* ---------------- Freestanding byte/string helpers (no libc) ---------------- */

static void vo_memzero(void *dst, size_t len)
{
    volatile uint8_t *p = (volatile uint8_t *)dst;
    size_t i;
    for (i = 0u; i < len; i++) {
        p[i] = 0u;
    }
}

static void vo_memcpy(void *dst, const void *src, size_t len)
{
    volatile uint8_t *d = (volatile uint8_t *)dst;
    const volatile uint8_t *s = (const volatile uint8_t *)src;
    size_t i;
    for (i = 0u; i < len; i++) {
        d[i] = s[i];
    }
}

static int vo_memeq(const void *a, const void *b, size_t len)
{
    const volatile uint8_t *pa = (const volatile uint8_t *)a;
    const volatile uint8_t *pb = (const volatile uint8_t *)b;
    uint8_t diff = 0u;
    size_t i;
    for (i = 0u; i < len; i++) {
        diff |= (uint8_t)(pa[i] ^ pb[i]);
    }
    return diff == 0u;
}

static int vo_streq(const char *a, const char *b)
{
    size_t i = 0u;
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return a[i] == b[i];
}

static void vo_strlcpy(char *dst, const char *src, size_t cap)
{
    size_t i = 0u;
    if (dst == NULL || cap == 0u) {
        return;
    }
    if (src != NULL) {
        while (i + 1u < cap && src[i] != '\0') {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24u)
         | ((uint32_t)p[1] << 16u)
         | ((uint32_t)p[2] <<  8u)
         |  (uint32_t)p[3];
}

static uint64_t read_be64(const uint8_t *p)
{
    return ((uint64_t)read_be32(p) << 32u) | (uint64_t)read_be32(p + 4u);
}

static void write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24u) & 0xFFu);
    p[1] = (uint8_t)((v >> 16u) & 0xFFu);
    p[2] = (uint8_t)((v >>  8u) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static void vo_log(const z63_api_t *api, uint32_t level, unsigned idx)
{
    if (api != NULL && api->log_write != NULL) {
        const vo_log_entry_t *e = &s_log_messages[idx];
        (void)api->log_write(level, e->tag, e->msg);
    }
}

static z63_status_t vo_check_menu_api(const z63_api_t *api)
{
    if (api == NULL || api->abi_version < ZMOD_ABI_VERSION_1) {
        return Z63_ERR_UNSUPPORTED;
    }
    if ((api->caps & Z63_VORIENT_MENU_CAPS) != Z63_VORIENT_MENU_CAPS ||
        api->log_write == NULL ||
        api->file_open == NULL ||
        api->file_read == NULL ||
        api->file_write == NULL ||
        api->file_close == NULL ||
        api->menu_register_item == NULL) {
        return Z63_ERR_DENIED;
    }
    return Z63_OK;
}

static z63_status_t vo_check_api(const z63_api_t *api)
{
    z63_status_t status = vo_check_menu_api(api);
    if (status != Z63_OK)
        return status;
    if ((api->caps & Z63_VORIENT_REQUIRED_CAPS) != Z63_VORIENT_REQUIRED_CAPS ||
        api->sensor_get_orientation_deg == NULL ||
        api->sensor_get_rec_state == NULL ||
        api->media_pread == NULL ||
        api->media_pwrite_cas == NULL) {
        return Z63_ERR_DENIED;
    }
    return Z63_OK;
}

static z63_status_t normalize_quarter_turn(int32_t deg, int32_t *out_norm)
{
    int32_t norm = deg % 360;
    if (norm < 0) {
        norm += 360;
    }
    if (norm != 0 && norm != 90 && norm != 180 && norm != 270) {
        return Z63_ERR_INVALID;
    }
    if (out_norm != NULL) {
        *out_norm = norm;
    }
    return Z63_OK;
}

/* ---------------- 36-byte QuickTime / ISO 14496-12 tkhd matrix ---------------- */

z63_status_t z63_video_orient_encode_matrix(
    int32_t rotation_deg,
    uint8_t out_matrix[Z63_VORIENT_MATRIX_BYTES]
)
{
    int32_t norm = 0;
    uint32_t m[9];
    unsigned i;

    if (out_matrix == NULL) {
        return Z63_ERR_INVALID;
    }
    if (normalize_quarter_turn(rotation_deg, &norm) != Z63_OK) {
        return Z63_ERR_INVALID;
    }

    for (i = 0u; i < 9u; i++) {
        m[i] = 0u;
    }
    m[8] = 0x40000000u; /* w = 1.0 in 2.30 fixed-point */

    if (norm == 0) {
        m[0] = 0x00010000u; /* a =  1.0 */
        m[4] = 0x00010000u; /* d =  1.0 */
    } else if (norm == 90) {
        m[1] = 0x00010000u; /* b =  1.0 */
        m[3] = 0xFFFF0000u; /* c = -1.0 */
    } else if (norm == 180) {
        m[0] = 0xFFFF0000u; /* a = -1.0 */
        m[4] = 0xFFFF0000u; /* d = -1.0 */
    } else { /* 270 */
        m[1] = 0xFFFF0000u; /* b = -1.0 */
        m[3] = 0x00010000u; /* c =  1.0 */
    }

    for (i = 0u; i < 9u; i++) {
        write_be32(out_matrix + (i * 4u), m[i]);
    }
    return Z63_OK;
}

z63_status_t z63_video_orient_decode_matrix_deg(
    const uint8_t matrix[Z63_VORIENT_MATRIX_BYTES],
    int32_t *out_deg
)
{
    static const int32_t angles[4] = { 0, 90, 180, 270 };
    uint8_t expected[Z63_VORIENT_MATRIX_BYTES];
    unsigned i;

    if (matrix == NULL || out_deg == NULL) {
        return Z63_ERR_INVALID;
    }
    for (i = 0u; i < 4u; i++) {
        (void)z63_video_orient_encode_matrix(angles[i], expected);
        /* Translation does not affect rotation. Accept nonnegative 16.16 origins. */
        if (vo_memeq(matrix, expected, 24) && vo_memeq(matrix + 32, expected + 32, 4) &&
            !(matrix[24] & 128) && !(matrix[28] & 128)) {
            *out_deg = angles[i];
            return Z63_OK;
        }
    }
    return Z63_ERR_INVALID;
}

/* ---------------- Persistent Config I/O (NikonRuntime/data/video_orient/config.ini) ---------------- */

z63_status_t z63_video_orient_load_config(const z63_api_t *api, uint32_t *out_mode)
{
    uint8_t buf[64];
    int32_t fd, n;
    size_t i;

    if (api == NULL || out_mode == NULL || api->file_open == NULL ||
        api->file_read == NULL || api->file_close == NULL) {
        return Z63_ERR_INVALID;
    }

    fd = api->file_open(Z63_VORIENT_CONFIG_PATH, Z63_O_RDONLY);
    if (fd < 0) {
        if (fd == (int32_t)Z63_ERR_DENIED) {
            return Z63_ERR_DENIED;
        }
        /* Default to AUTO (REC Start) when config.ini does not exist yet */
        *out_mode = Z63_VORIENT_MODE_AUTO_REC_START;
        return Z63_OK;
    }

    vo_memzero(buf, sizeof(buf));
    n = api->file_read(fd, buf, sizeof(buf) - 1u);
    (void)api->file_close(fd);
    if (n <= 0) {
        return Z63_ERR_INVALID;
    }

    /* Scan for "mode=<digit>" */
    for (i = 0u; i + 5u <= (size_t)n; i++) {
        if (buf[i] == (uint8_t)'m' &&
            buf[i + 1u] == (uint8_t)'o' &&
            buf[i + 2u] == (uint8_t)'d' &&
            buf[i + 3u] == (uint8_t)'e' &&
            buf[i + 4u] == (uint8_t)'=') {
            uint8_t ch = buf[i + 5u];
            if (ch >= (uint8_t)'0' && ch < (uint8_t)('0' + Z63_VORIENT_MODE_COUNT)) {
                uint32_t val = (uint32_t)(ch - (uint8_t)'0');
                /* Ensure next char is EOF or newline/whitespace */
                if (i + 6u == (size_t)n ||
                    buf[i + 6u] == (uint8_t)'\n' ||
                    buf[i + 6u] == (uint8_t)'\r' ||
                    buf[i + 6u] == (uint8_t)' ') {
                    *out_mode = val;
                    return Z63_OK;
                }
            }
            return Z63_ERR_INVALID;
        }
    }

    return Z63_ERR_INVALID;
}

z63_status_t z63_video_orient_save_config(const z63_api_t *api, uint32_t mode)
{
    uint8_t line[7];
    int32_t fd, written;
    z63_status_t close_st;

    if (api == NULL || mode >= Z63_VORIENT_MODE_COUNT ||
        api->file_open == NULL || api->file_write == NULL || api->file_close == NULL) {
        return Z63_ERR_INVALID;
    }

    line[0] = (uint8_t)'m';
    line[1] = (uint8_t)'o';
    line[2] = (uint8_t)'d';
    line[3] = (uint8_t)'e';
    line[4] = (uint8_t)'=';
    line[5] = (uint8_t)((uint8_t)'0' + (uint8_t)mode);
    line[6] = (uint8_t)'\n';

    fd = api->file_open(
        Z63_VORIENT_CONFIG_PATH,
        Z63_O_WRONLY | Z63_O_CREAT | Z63_O_TRUNC
    );
    if (fd < 0) {
        return (fd == (int32_t)Z63_ERR_DENIED) ? Z63_ERR_DENIED : Z63_ERR_IO;
    }

    written = api->file_write(fd, line, sizeof(line));
    close_st = api->file_close(fd);
    if (written != (int32_t)sizeof(line) || close_st != Z63_OK) {
        return Z63_ERR_IO;
    }
    return Z63_OK;
}

/* ---------------- Runtime Menu Registration & Callback ---------------- */

static z63_status_t register_orient_menu(z63_video_orient_state_t *st);

static void translate_matrix(uint8_t *matrix, int32_t angle, uint32_t w, uint32_t h)
{
    write_be32(matrix + 24, angle == 90 ? h : angle == 180 ? w : 0);
    write_be32(matrix + 28, angle == 270 ? w : angle == 180 ? h : 0);
}

/* Native muxing uses an opaque writer identity, never a path. The provider
 * serializes events and drains all callbacks before detach returns. */
static struct {
    uintptr_t id;
    int32_t degrees;
} writers[8];
static const z63_writer_service_t *writer_service;
static uint32_t writer_mode;

static void writer_close(uintptr_t id)
{
    for (unsigned i = 0; i < 8; ++i)
        if (writers[i].id == id) writers[i].id = 0;
}

static void writer_sample(uintptr_t id, uint32_t count, int32_t pose_cw)
{
    if (count || !id) return;
    writer_close(id);
    uint32_t mode = __atomic_load_n(&writer_mode, __ATOMIC_ACQUIRE);
    int32_t angle;
    switch (mode) {
    case Z63_VORIENT_MODE_AUTO_REC_START:
        if (pose_cw != 90 && pose_cw != 270 && pose_cw != 180) return;
        angle = pose_cw;
        break;
    case Z63_VORIENT_MODE_FORCE_90_CW: angle = 90; break;
    case Z63_VORIENT_MODE_FORCE_270_CW: angle = 270; break;
    case Z63_VORIENT_MODE_FORCE_180: angle = 180; break;
    default: return;
    }
    for (unsigned i = 0; i < 8; ++i) {
        if (writers[i].id) continue;
        writers[i].id = id;
        writers[i].degrees = angle;
        return;
    }
}

static void writer_matrix(uintptr_t id, uint8_t *matrix, uint32_t width, uint32_t height)
{
    if (!id || !matrix || !width || !height || width > 32767 || height > 32767 ||
        !__atomic_load_n(&writer_mode, __ATOMIC_ACQUIRE)) return;
    for (unsigned i = 0; i < 8; ++i) {
        if (writers[i].id != id) continue;
        uint8_t identity[36];
        z63_video_orient_encode_matrix(0, identity);
        if (!vo_memeq(matrix, identity, 36)) return;
        int32_t angle = writers[i].degrees;
        z63_video_orient_encode_matrix(angle, matrix);
        translate_matrix(matrix, angle, width << 16, height << 16);
        return;
    }
}

static void publish_track_matrix(const z63_video_orient_state_t *st)
{
    __atomic_store_n(&writer_mode, st->mode, __ATOMIC_RELEASE);
    const z63_movie_diag_ops_t *movie = z63_movie_diag(st->api);
    if (!movie) return;
    int32_t angle = 0;
    switch (st->mode) {
    case Z63_VORIENT_MODE_FORCE_90_CW: angle = 90; break;
    case Z63_VORIENT_MODE_FORCE_270_CW: angle = 270; break;
    case Z63_VORIENT_MODE_FORCE_180: angle = 180; break;
    default: break;
    }
    uint8_t matrix[Z63_VORIENT_MATRIX_BYTES];
    if (z63_video_orient_encode_matrix(angle, matrix) == Z63_OK)
        movie->set_track_matrix(matrix);
}

static void on_menu_mode_change(uint32_t new_value, void *user_ctx)
{
    z63_video_orient_state_t *st = (z63_video_orient_state_t *)user_ctx;
    if (st == NULL || new_value >= Z63_VORIENT_MODE_COUNT) {
        return;
    }
    st->mode = new_value;
    if (st->api != NULL) {
        if (z63_video_orient_save_config(st->api, new_value) == Z63_OK) {
            vo_log(st->api, 1u, VO_LOG_CFG_SAVED);
        }
        publish_track_matrix(st);
        (void)register_orient_menu(st);
    }
}

static z63_status_t register_orient_menu(z63_video_orient_state_t *st)
{
    z63_menu_item_t item;

    if (st == NULL || st->api == NULL || st->api->menu_register_item == NULL) {
        return Z63_ERR_INVALID;
    }

    vo_memzero(&item, sizeof(item));
    item.id            = Z63_VORIENT_MENU_ID;
    item.label         = Z63_VORIENT_MENU_LABEL;
    item.option_count  = Z63_VORIENT_MODE_COUNT;
    item.current_value = st->mode;
    item.option_labels = s_mode_option_labels;
    item.on_change     = on_menu_mode_change;
    item.user_ctx      = st;

    return st->api->menu_register_item(&item);
}

/* ---------------- ISO BMFF / QuickTime MP4/MOV Box Parser ---------------- */

typedef struct vo_box_info {
    uint32_t type;
    uint32_t hdr_size;
    uint64_t box_offset;
    uint64_t box_size;      /* 0 only at top-level when size==0 (extends to EOF) */
    uint64_t payload_offset;
    uint64_t payload_size;
    int      to_eof;
} vo_box_info_t;

typedef struct vo_video_track_target {
    uint32_t width, height; /* unsigned 16.16 tkhd dimensions */
    uint64_t matrix_file_offset;
    uint8_t  orig_matrix[Z63_VORIENT_MATRIX_BYTES];
} vo_video_track_target_t;

/* Read an ISO BMFF box header at `offset`.
 * If `has_parent_end` is 1, the box must fit completely within `[offset, parent_end)`.
 * If `has_parent_end` is 0 (top-level), verifies the box's final byte exists in the file
 * unless `size == 0` (to_eof).
 * Returns:
 *   1 on valid box header
 *   0 on clean EOF at `offset` (only when `has_parent_end == 0`)
 *   negative z63_status_t on error or malformed/truncated box
 */
static int read_box_header(
    const z63_api_t *api,
    const char *path,
    uint64_t offset,
    int has_parent_end,
    uint64_t parent_end,
    vo_box_info_t *out_box
)
{
    uint8_t hdr[8];
    uint8_t ext[8];
    uint8_t probe = 0u;
    int32_t n;
    uint32_t size32, type;
    uint64_t box_size = 0ULL;
    uint32_t hdr_size = 8u;
    int to_eof = 0;

    if (has_parent_end && offset >= parent_end) {
        return 0;
    }
    if (has_parent_end && (parent_end - offset) < 8ULL) {
        return (int)Z63_ERR_INVALID;
    }

    n = api->media_pread(path, offset, hdr, 8u);
    if (n == 0) {
        return has_parent_end ? (int)Z63_ERR_INVALID : 0;
    }
    if (n < 0) {
        return (int)n;
    }
    if (n < 8) {
        return (int)Z63_ERR_INVALID;
    }

    size32 = read_be32(hdr);
    type   = read_be32(hdr + 4u);

    if (size32 == 1u) {
        if (has_parent_end && (parent_end - offset) < 16ULL) {
            return (int)Z63_ERR_INVALID;
        }
        n = api->media_pread(path, offset + 8ULL, ext, 8u);
        if (n < 0) {
            return (int)n;
        }
        if (n != 8) {
            return (int)Z63_ERR_INVALID;
        }
        box_size = read_be64(ext);
        if (box_size < 16ULL || offset > (UINT64_MAX - box_size)) {
            return (int)Z63_ERR_INVALID;
        }
        hdr_size = 16u;
    } else if (size32 == 0u) {
        hdr_size = 8u;
        if (has_parent_end) {
            box_size = parent_end - offset;
        } else {
            box_size = 0ULL;
            to_eof = 1;
        }
    } else {
        if (size32 < 8u) {
            return (int)Z63_ERR_INVALID;
        }
        box_size = (uint64_t)size32;
        if (offset > (UINT64_MAX - box_size)) {
            return (int)Z63_ERR_INVALID;
        }
        hdr_size = 8u;
    }

    if (has_parent_end) {
        if (box_size < (uint64_t)hdr_size || box_size > (parent_end - offset)) {
            return (int)Z63_ERR_INVALID;
        }
    }

    /* Probe the last byte of any bounded box to detect truncated files fail-closed */
    if (!to_eof) {
        n = api->media_pread(path, offset + box_size - 1ULL, &probe, 1u);
        if (n != 1) {
            return (int)Z63_ERR_INVALID;
        }
    }

    out_box->type           = type;
    out_box->hdr_size       = hdr_size;
    out_box->box_offset     = offset;
    out_box->box_size       = box_size;
    out_box->payload_offset = offset + (uint64_t)hdr_size;
    out_box->payload_size   = to_eof ? 0ULL : (box_size - (uint64_t)hdr_size);
    out_box->to_eof         = to_eof;
    return 1;
}

static z63_status_t inspect_mdia_box(
    const z63_api_t *api,
    const char *path,
    uint64_t mdia_payload_off,
    uint64_t mdia_end,
    int *out_has_hdlr,
    uint32_t *out_handler_type
)
{
    uint64_t pos = mdia_payload_off;
    unsigned iter = 0u;

    while (pos < mdia_end) {
        vo_box_info_t child;
        int rc;

        if (iter++ >= Z63_VORIENT_MAX_BOX_ITERS) {
            return Z63_ERR_INVALID;
        }
        rc = read_box_header(api, path, pos, 1, mdia_end, &child);
        if (rc <= 0) {
            return (rc < 0) ? (z63_status_t)rc : Z63_ERR_INVALID;
        }

        if (child.type == VO_BOX_HDLR) {
            uint8_t hdlr_buf[12];
            int32_t n;

            if (child.payload_size < Z63_VORIENT_HDLR_MIN_PAYLOAD) {
                return Z63_ERR_INVALID;
            }
            n = api->media_pread(path, child.payload_offset, hdlr_buf, sizeof(hdlr_buf));
            if (n != (int32_t)sizeof(hdlr_buf)) {
                return Z63_ERR_INVALID;
            }
            /* FullBox version must be 0 */
            if (hdlr_buf[0] != 0u) {
                return Z63_ERR_INVALID;
            }
            *out_has_hdlr = 1;
            *out_handler_type = read_be32(hdlr_buf + Z63_VORIENT_HDLR_TYPE_OFF);
        }

        pos += child.box_size;
    }

    return Z63_OK;
}

static z63_status_t inspect_trak_box(
    const z63_api_t *api,
    const char *path,
    uint64_t trak_payload_off,
    uint64_t trak_end,
    vo_video_track_target_t *targets,
    uint32_t *io_target_count
)
{
    uint64_t pos = trak_payload_off;
    unsigned iter = 0u;
    int has_tkhd = 0;
    int has_hdlr = 0;
    uint32_t handler_type = 0u;
    uint64_t matrix_off = 0ULL;
    uint8_t orig_matrix[Z63_VORIENT_MATRIX_BYTES];

    while (pos < trak_end) {
        vo_box_info_t child;
        int rc;

        if (iter++ >= Z63_VORIENT_MAX_BOX_ITERS) {
            return Z63_ERR_INVALID;
        }
        rc = read_box_header(api, path, pos, 1, trak_end, &child);
        if (rc <= 0) {
            return (rc < 0) ? (z63_status_t)rc : Z63_ERR_INVALID;
        }

        if (child.type == VO_BOX_TKHD) {
            uint8_t ver_flags[4];
            uint8_t version;
            uint64_t rel_mat_off;
            uint64_t min_payload;
            int32_t n;

            if (has_tkhd || child.payload_size < 4ULL) {
                return Z63_ERR_INVALID;
            }
            n = api->media_pread(path, child.payload_offset, ver_flags, 4u);
            if (n != 4) {
                return Z63_ERR_INVALID;
            }
            version = ver_flags[0];
            if (version == 0u) {
                min_payload = Z63_VORIENT_TKHD_V0_MIN_PAYLOAD;
                rel_mat_off = Z63_VORIENT_TKHD_V0_MATRIX_OFF;
            } else if (version == 1u) {
                min_payload = Z63_VORIENT_TKHD_V1_MIN_PAYLOAD;
                rel_mat_off = Z63_VORIENT_TKHD_V1_MATRIX_OFF;
            } else {
                return Z63_ERR_INVALID;
            }

            if (child.payload_size < min_payload) {
                return Z63_ERR_INVALID;
            }
            matrix_off = child.payload_offset + rel_mat_off;
            n = api->media_pread(path, matrix_off, orig_matrix, Z63_VORIENT_MATRIX_BYTES);
            if (n != (int32_t)Z63_VORIENT_MATRIX_BYTES) {
                return Z63_ERR_INVALID;
            }
            has_tkhd = 1;
        } else if (child.type == VO_BOX_MDIA) {
            z63_status_t st = inspect_mdia_box(
                api,
                path,
                child.payload_offset,
                child.box_offset + child.box_size,
                &has_hdlr,
                &handler_type
            );
            if (st != Z63_OK) {
                return st;
            }
        }

        pos += child.box_size;
    }

    if (!has_tkhd || !has_hdlr) {
        return Z63_ERR_INVALID;
    }

    /* Strictly target 'vide' tracks only; ignore 'soun', 'tmcd', 'meta', etc. */
    if (handler_type == VO_HDL_VIDE) {
        uint32_t idx = *io_target_count;
        if (idx >= Z63_VORIENT_MAX_VIDEO_TRACKS) {
            return Z63_ERR_NOMEM;
        }
        uint8_t size[8];
        if (api->media_pread(path, matrix_off + 36, size, sizeof(size)) != 8)
            return Z63_ERR_INVALID;
        targets[idx].width = read_be32(size);
        targets[idx].height = read_be32(size + 4);
        targets[idx].matrix_file_offset = matrix_off;
        vo_memcpy(targets[idx].orig_matrix, orig_matrix, Z63_VORIENT_MATRIX_BYTES);
        *io_target_count = idx + 1u;
    }

    return Z63_OK;
}

static z63_status_t inspect_moov_box(
    const z63_api_t *api,
    const char *path,
    const vo_box_info_t *moov,
    vo_video_track_target_t *targets,
    uint32_t *io_target_count
)
{
    uint64_t pos = moov->payload_offset;
    int has_end = !moov->to_eof;
    uint64_t moov_end = has_end ? (moov->box_offset + moov->box_size) : 0ULL;
    unsigned iter = 0u;

    if (has_end && moov->payload_size == 0ULL) {
        return Z63_ERR_INVALID;
    }

    while (!has_end || pos < moov_end) {
        vo_box_info_t child;
        int rc;

        if (iter++ >= Z63_VORIENT_MAX_BOX_ITERS) {
            return Z63_ERR_INVALID;
        }
        rc = read_box_header(api, path, pos, has_end, moov_end, &child);
        if (rc == 0) {
            break;
        }
        if (rc < 0) {
            return (z63_status_t)rc;
        }
        if (child.to_eof) {
            /* Child boxes inside moov must have bounded size */
            return Z63_ERR_INVALID;
        }

        if (child.type == VO_BOX_TRAK) {
            z63_status_t st = inspect_trak_box(
                api,
                path,
                child.payload_offset,
                child.box_offset + child.box_size,
                targets,
                io_target_count
            );
            if (st != Z63_OK) {
                return st;
            }
        }

        pos += child.box_size;
    }

    return Z63_OK;
}

z63_status_t z63_video_orient_patch_clip(
    const z63_api_t *api,
    const char *dcim_rel_path,
    int32_t rotation_deg,
    uint32_t *out_patched_tracks
)
{
    uint8_t target_matrix[Z63_VORIENT_MATRIX_BYTES];
    vo_video_track_target_t targets[Z63_VORIENT_MAX_VIDEO_TRACKS];
    uint32_t target_count = 0u;
    uint32_t patched_count = 0u;
    uint64_t pos = 0ULL;
    unsigned iter = 0u;
    int found_moov = 0;
    uint32_t i;
    z63_status_t st;

    if (out_patched_tracks != NULL) {
        *out_patched_tracks = 0u;
    }
    if (api == NULL || dcim_rel_path == NULL || dcim_rel_path[0] == '\0' ||
        api->media_pread == NULL || api->media_pwrite_cas == NULL) {
        return Z63_ERR_INVALID;
    }

    st = z63_video_orient_encode_matrix(rotation_deg, target_matrix);
    if (st != Z63_OK) {
        return st;
    }

    /* Pass 1: Validate all top-level boxes & moov hierarchy before any write */
    while (iter < Z63_VORIENT_MAX_BOX_ITERS) {
        vo_box_info_t top_box;
        int rc = read_box_header(api, dcim_rel_path, pos, 0, 0ULL, &top_box);
        if (rc == 0) {
            break;
        }
        if (rc < 0) {
            return (z63_status_t)rc;
        }
        iter++;

        if (top_box.type == VO_BOX_MOOV) {
            found_moov = 1;
            st = inspect_moov_box(api, dcim_rel_path, &top_box, targets, &target_count);
            if (st != Z63_OK) {
                return st;
            }
        }

        if (top_box.to_eof) {
            break;
        }
        pos += top_box.box_size;
    }

    if (!found_moov || target_count == 0u) {
        return Z63_ERR_INVALID;
    }

    /* Reject unknown scaling, shear and crop transforms before the first write. */
    for (i = 0; i < target_count; ++i) {
        const vo_video_track_target_t *t = &targets[i];
        int32_t old;
        if (z63_video_orient_decode_matrix_deg(t->orig_matrix, &old) != Z63_OK ||
            !t->width || !t->height || ((t->width | t->height) & 0x80000000u))
            return Z63_ERR_INVALID;
        uint32_t x = read_be32(t->orig_matrix + 24), y = read_be32(t->orig_matrix + 28);
        if ((x || y) && (x != (old == 90 ? t->height : old == 180 ? t->width : 0) ||
                         y != (old == 270 ? t->width : old == 180 ? t->height : 0)))
            return Z63_ERR_INVALID;
    }
    int32_t angle;
    if (normalize_quarter_turn(rotation_deg, &angle) != Z63_OK) return Z63_ERR_INVALID;
    for (i = 0u; i < target_count; i++) {
        const vo_video_track_target_t *t = &targets[i];
        translate_matrix(target_matrix, angle, t->width, t->height);
        if (vo_memeq(targets[i].orig_matrix, target_matrix, Z63_VORIENT_MATRIX_BYTES)) {
            continue;
        }
        st = api->media_pwrite_cas(
            dcim_rel_path,
            targets[i].matrix_file_offset,
            targets[i].orig_matrix,
            target_matrix,
            Z63_VORIENT_MATRIX_BYTES
        );
        if (st != Z63_OK) {
            return st;
        }
        patched_count++;
    }

    if (out_patched_tracks != NULL) {
        *out_patched_tracks = patched_count;
    }
    return Z63_OK;
}

/* ---------------- Lifecycle & Recording-Start Lock State Machine ---------------- */

z63_status_t z63_video_orient_init(
    const z63_api_t *api,
    z63_video_orient_state_t *st
)
{
    z63_status_t status;
    uint32_t loaded_mode = Z63_VORIENT_MODE_AUTO_REC_START;

    if (st == NULL) {
        return Z63_ERR_INVALID;
    }
    status = vo_check_menu_api(api);
    if (status != Z63_OK) {
        return status;
    }

    vo_memzero(st, sizeof(*st));
    st->api            = api;
    st->mode           = Z63_VORIENT_MODE_AUTO_REC_START;
    st->prev_rec_state = Z63_REC_IDLE;

    if (z63_video_orient_load_config(api, &loaded_mode) == Z63_OK &&
        loaded_mode < Z63_VORIENT_MODE_COUNT) {
        st->mode = loaded_mode;
    }

    status = register_orient_menu(st);
    if (status != Z63_OK) {
        return status;
    }

    publish_track_matrix(st);
    vo_log(api, 1u, VO_LOG_INIT_OK);
    return Z63_OK;
}

z63_status_t z63_video_orient_step(
    const z63_api_t *api,
    z63_video_orient_state_t *st
)
{
    uint32_t rec_state = Z63_REC_IDLE;
    char clip_path[256];
    z63_status_t status;

    if (st == NULL) {
        return Z63_ERR_INVALID;
    }
    status = vo_check_api(api);
    if (status != Z63_OK) {
        return status;
    }
    st->api = api;

    vo_memzero(clip_path, sizeof(clip_path));
    status = api->sensor_get_rec_state(&rec_state, clip_path, sizeof(clip_path));
    if (status != Z63_OK) {
        return status;
    }

    if (clip_path[sizeof(clip_path)-1]) return Z63_ERR_INVALID;
    if (rec_state == Z63_REC_IDLE) {
        st->prev_rec_state = Z63_REC_IDLE;
        st->has_locked_deg = 0u;
        return Z63_OK;
    }

    if (rec_state == Z63_REC_ACTIVE) {
        if (st->prev_rec_state == Z63_REC_ACTIVE &&
            (!clip_path[0] || !st->active_path[0] || vo_streq(clip_path, st->active_path))) {
            if (clip_path[0] && !st->active_path[0])
                vo_strlcpy(st->active_path, clip_path, sizeof(st->active_path));
            return Z63_OK;
        }
        st->prev_rec_state = Z63_REC_ACTIVE;
        st->has_locked_deg = 0;
        st->last_finalized_path[0] = 0;
        vo_strlcpy(st->active_path, clip_path, sizeof(st->active_path));
        if (st->mode == Z63_VORIENT_MODE_OFF) return Z63_OK;
        if (st->mode == Z63_VORIENT_MODE_AUTO_REC_START) {
            int32_t raw;
            if (api->sensor_get_orientation_deg(&raw) != Z63_OK ||
                normalize_quarter_turn(raw, &st->locked_deg) != Z63_OK)
                return Z63_OK; /* Never substitute a later pose. */
        } else {
            st->locked_deg = st->mode == Z63_VORIENT_MODE_FORCE_90_CW ? 90 :
                             st->mode == Z63_VORIENT_MODE_FORCE_270_CW ? 270 : 180;
        }
        st->has_locked_deg = 1;
        vo_log(api, 1u, VO_LOG_REC_LOCK);
        return Z63_OK;
    }

    if (rec_state == Z63_REC_FINALIZED) {
        int32_t target_deg = 0;
        uint32_t patched = 0u;

        if (clip_path[0] == '\0') {
            return Z63_ERR_INVALID;
        }
        /* Avoid re-processing the same finalized clip on repeated polls */
        if (st->prev_rec_state == Z63_REC_FINALIZED &&
            vo_streq(st->last_finalized_path, clip_path)) {
            return Z63_OK;
        }

        if (st->prev_rec_state == Z63_REC_ACTIVE && st->active_path[0] &&
            !vo_streq(st->active_path, clip_path)) return Z63_OK;
        if (!st->has_locked_deg || st->mode == Z63_VORIENT_MODE_OFF || !st->locked_deg) {
            st->prev_rec_state = Z63_REC_FINALIZED;
            st->has_locked_deg = 0u;
            vo_strlcpy(st->last_finalized_path, clip_path, sizeof(st->last_finalized_path));
            return Z63_OK;
        }
        target_deg = st->locked_deg;
        status = z63_video_orient_patch_clip(api, clip_path, target_deg, &patched);
        if (status != Z63_OK) {
            vo_log(api, 3u, VO_LOG_PATCH_FAIL);
            return status;
        }

        st->prev_rec_state   = Z63_REC_FINALIZED;
        st->has_locked_deg   = 0u;
        st->last_applied_deg = target_deg;
        st->clips_processed += 1u;
        st->tracks_patched  += patched;
        vo_strlcpy(st->last_finalized_path, clip_path, sizeof(st->last_finalized_path));

        vo_log(api, 1u, (patched > 0u) ? VO_LOG_PATCH_OK : VO_LOG_PATCH_NOOP);
        return Z63_OK;
    }

    return Z63_ERR_INVALID;
}

static void vo_poll(void *ctx)
{
    z63_video_orient_state_t *st = ctx;
    (void)z63_video_orient_step(st->api, st);
}

int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    z63_status_t st;

    if (ctx && (ctx->flags & Z63_MOD_FLAG_UNLOAD)) {
        if (writer_service) {
            st = writer_service->detach();
            if (st != Z63_OK) return st;
            writer_service = NULL;
            vo_memzero(writers, sizeof(writers));
        }
        if (s_global_state.polling)
            return s_global_state.api->task_poll_register(NULL, &s_global_state, 0);
        return Z63_OK;
    }

    st = z63_video_orient_init(api, &s_global_state);
    if (st != Z63_OK) {
        return st;
    }

    if (api->struct_size >= offsetof(z63_api_extended_t, video_writer) + sizeof(writer_service)) {
        const z63_writer_service_t *ops = ((const z63_api_extended_t *)api)->video_writer;
        if (ops && ops->attach && ops->detach &&
            ops->attach(writer_sample, writer_matrix, writer_close) == Z63_OK) {
            writer_service = ops;
            return Z63_OK;
        }
    }
    /* A native target may provide configuration UI before its recording
     * lifecycle has been verified. Never manufacture a recording state or
     * modify media when the automation capabilities were not granted. */
    if ((api->caps & Z63_VORIENT_REQUIRED_CAPS) != Z63_VORIENT_REQUIRED_CAPS) {
        (void)api->log_write(1u, "video_orient",
                            "menu ready; recording automation unavailable");
        return Z63_OK;
    }
    if (api->struct_size >= offsetof(z63_api_t, task_poll_register) + sizeof(api->task_poll_register)
        && api->task_poll_register) {
        st = api->task_poll_register(vo_poll, &s_global_state, 100);
        if (st == Z63_OK) s_global_state.polling = 1;
        else vo_log(api, 3u, VO_LOG_PATCH_FAIL);
        return Z63_OK;
    }
    return z63_video_orient_step(api, &s_global_state);
}
