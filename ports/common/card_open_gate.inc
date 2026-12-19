/* DO_NOT_FLASH. Optional QEMU-only movie mailbox and guest FATFS bridge. */
#if Z63_OPEN_GATE_QEMU
#include "target_profile.h"
#define MOVIE_MMIO ((volatile uint64_t *)0x15488040ULL)
#define MOVIE_MAGIC 0x4f474d01u

static int movie_available(void)
{
    return diag_translate((uintptr_t)MOVIE_MMIO, 0) == (uintptr_t)MOVIE_MMIO &&
           MOVIE_MMIO[0] == MOVIE_MAGIC;
}

static void movie_set_hevc_rate(uint32_t kbps)
{
    STATE->movie_kbps = kbps;
}

static void movie_set_track_matrix(const uint8_t matrix[36])
{
    memcpy(STATE->movie_matrix, matrix, sizeof(STATE->movie_matrix));
}

static z63_status_t movie_trigger(uint32_t *sequence, uint32_t *video_mode)
{
    if (!movie_available()) return Z63_ERR_UNSUPPORTED;
    uint64_t event = MOVIE_MMIO[1];
    *sequence = (uint32_t)event;
    *video_mode = event >> 32;
    return Z63_OK;
}

static z63_status_t movie_encode(uint32_t width, uint32_t height, uint32_t fps,
                                  void *output, uint8_t track_matrix[36])
{
    if (!movie_available()) return Z63_ERR_UNSUPPORTED;
    if (display_menu_open() || !STATE->movie_kbps) return Z63_ERR_UNAVAILABLE;

    struct {
        diag_nv12_t frame;
        uint64_t output;
        uint32_t width, height, fps, capacity, kbps, reserved;
    } request = {
        .output = diag_ram(output, Z63_MOVIE_DIAG_CAPACITY, 1),
        .width = width, .height = height, .fps = fps,
        .capacity = Z63_MOVIE_DIAG_CAPACITY, .kbps = STATE->movie_kbps,
    };
    _Static_assert(sizeof(request) == 64, "Open Gate mailbox request");
    uint64_t pa = diag_ram(&request, sizeof(request), 0);
    if (!pa || !request.output) return Z63_ERR_INVALID;
    if (!diag_nv12(&request.frame)) return Z63_ERR_UNAVAILABLE;
    memcpy(track_matrix, STATE->movie_matrix, sizeof(STATE->movie_matrix));
    __asm__ volatile("dsb sy" ::: "memory");
    MOVIE_MMIO[3] = pa;
    __asm__ volatile("dsb sy" ::: "memory");
    return MOVIE_MMIO[2] == 1 ? Z63_OK : Z63_ERR_IO;
}

static int movie_path(char path[32], uint32_t slot, uint32_t staging)
{
    if (slot > 9999 || staging > 1) return 0;
    string_copy(path, "A:\\DCIM\\100Z63OG\\Z63_0000", 32);
    for (unsigned i = 0; i < 4; ++i, slot /= 10)
        path[24 - i] = '0' + slot % 10;
    return string_copy(path + 25, staging ? ".TMP" : ".MOV", 7);
}

static int32_t movie_open(uint32_t slot, uint32_t staging)
{
    char path[32];
    if (!movie_path(path, slot, staging)) return Z63_ERR_INVALID;
    if (!movie_available()) return Z63_ERR_UNSUPPORTED;
    if (staging) {
        (void)MKDIR("A:\\DCIM");
        (void)MKDIR("A:\\DCIM\\100Z63OG");
    }
    return OPEN(path, staging ? 0x301 : 0, 0);
}

static z63_status_t movie_finish(uint32_t slot, uint32_t publish)
{
    char from[32], to[32];
    if (publish > 1 || !movie_path(from, slot, 1) ||
        !movie_path(to, slot, 0)) return Z63_ERR_INVALID;
    if (!movie_available()) return Z63_ERR_UNSUPPORTED;
    int32_t (*remove_file)(const char *) = (int32_t (*)(const char *))TARGET_CARD_REMOVE;
    if (!publish) return remove_file(from) ? Z63_ERR_IO : Z63_OK;
    int32_t (*rename_file)(const char *, const char *) = (int32_t (*)(const char *, const char *))0x402e3980ULL;
    return rename_file(from, to) ? Z63_ERR_IO : Z63_OK;
}

#endif
