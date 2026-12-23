/* C2.01 real-hardware shutter audio descriptor adapter.
 * Supports direct 48 kHz stereo PCM from WAV files on card when selected via
 * shutter_sound.zmod, falling back to 3x linear upsample of the 16 kHz ABI
 * table if needed. Updates the 20 stock shutter PCM descriptors
 * (0xa03ab9640..0xa03ab9778, stride 0x10: uint64_t ptr at +0x00,
 * uint32_t len at +0x08) in RAM. Slot 19 +0x0c holds 0x42 and is untouched.
 *
 * Confirmed 4-slot-per-type layout (Types A-E) in eg2010_0201i0.bi:
 *   i % 4 == 0 (0,4,8,12,16): short-exposure single shot & preview (0x40f895a4)
 *   i % 4 == 1 (1,5,9,13,17): long-exposure shutter start (1st curtain)
 *   i % 4 == 2 (2,6,10,14,18): long-exposure shutter end (2nd curtain)
 *   i % 4 == 3 (3,7,11,15,19): continuous burst (Ch/Cl)
 * Custom WAV audio is written to i % 4 != 2; i % 4 == 2 gets silence so long
 * exposures play the shutter sound only once on shutter start.
 *
 * The shutter engine submits a descriptor as one PCM submission (w1 = byte
 * length, w2 = 1), and that submission's frame count is 16-bit. At 48 kHz the
 * useful maximum is therefore 65535 frames. 65472 frames (1364 ms, 261888 B)
 * is the largest 192-byte-padded (1 ms) buffer below it. A 88208-frame
 * (1.84 s) WAV is too long for one submission and was silent on camera;
 * lengths above this cap are truncated here. They cannot be chained through
 * the stock descriptor path. */
#define SHUTTER_AUDIO_MAGIC  0x4133365Au
#define SHUTTER_DESC_BASE    0xa03ab9640ULL
#define SHUTTER_DESC_COUNT   20u
#define SHUTTER_SPLIT_PC     0x40f88fb4ULL
#define SHUTTER_SPLIT_ORIG   0x7100169fu /* cmp w20, #5 */
#define SHUTTER_SPLIT_SINGLE 0x14000014u /* b #0x40f89004 */
#define SHUTTER_PCM_FRAMES 65472u
_Static_assert(SHUTTER_PCM_FRAMES <= 65535u, "shutter PCM submission frame limit");
#define SHUTTER_PCM_SAMPLES (SHUTTER_PCM_FRAMES * 2u)
#define SHUTTER_PCM_BYTES (SHUTTER_PCM_SAMPLES * 2u)
#define SHUTTER_SILENT_BYTES 7680u
#define SHUTTER_MAX_WAV_FILE 262144u

struct shutter_audio_state {
    uint64_t stock_ptr[SHUTTER_DESC_COUNT];
    uint32_t stock_len[SHUTTER_DESC_COUNT];
    uint32_t saved;
    uint32_t active;
    uint32_t has_stock_crc;
    uint32_t stock_crc;
    uint32_t stock_count;
    char last_wav_path[96];
    int16_t silent_pcm[SHUTTER_SILENT_BYTES / 2u] __attribute__((aligned(64)));
    int16_t pcm[SHUTTER_PCM_SAMPLES] __attribute__((aligned(64)));
};

typedef struct {
    uint32_t magic;
    uint32_t sample_rate;
    uint32_t sample_count;
    uint32_t gain_pct;
    uint32_t crc32;
    int16_t samples[8000];
} shutter_audio_table_wire_t;

_Static_assert(sizeof(shutter_audio_table_wire_t) == 16020u, "shutter audio wire size");

static uint32_t sa_le16(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t sa_le32(const uint8_t *p)
{
    return sa_le16(p) | (sa_le16(p + 2) << 16);
}

static int32_t sa_s16(const uint8_t *p)
{
    uint32_t v = sa_le16(p);
    return v >= 32768u ? (int32_t)v - 65536 : (int32_t)v;
}

static int sa_fourcc(const uint8_t *p, const char *id)
{
    return p[0] == (uint8_t)id[0] && p[1] == (uint8_t)id[1] &&
           p[2] == (uint8_t)id[2] && p[3] == (uint8_t)id[3];
}

static shutter_audio_state_t *shutter_audio_ensure(void)
{
    if (!STATE->shutter_audio) {
        shutter_audio_state_t *s = service_alloc(sizeof(*s), 64u);
        if (!s) {
            return NULL;
        }
        memset(s, 0, sizeof(*s));
        STATE->shutter_audio = s;
    }
    return STATE->shutter_audio;
}

static void shutter_audio_note_wav_path(const char *path)
{
    static const char prefix[] = "NikonRuntime/data/shutter_sound/";
    if (!path) {
        return;
    }
    size_t plen = sizeof(prefix) - 1u;
    size_t n = 0;
    while (path[n]) {
        if (n < plen && path[n] != prefix[n]) {
            return;
        }
        if (n >= 95u) {
            return;
        }
        n++;
    }
    if (n <= plen + 4u) {
        return;
    }
    char c0 = path[n - 4u], c1 = path[n - 3u], c2 = path[n - 2u], c3 = path[n - 1u];
    if (c0 != '.' || (c1 != 'w' && c1 != 'W') ||
        (c2 != 'a' && c2 != 'A') || (c3 != 'v' && c3 != 'V')) {
        return;
    }
    shutter_audio_state_t *s = shutter_audio_ensure();
    if (!s) {
        return;
    }
    memcpy(s->last_wav_path, path, n + 1u);
}

static void shutter_audio_note_stock(const void *baseline, size_t len)
{
    if (!baseline || len != sizeof(shutter_audio_table_wire_t)) {
        return;
    }
    shutter_audio_state_t *s = shutter_audio_ensure();
    if (!s) {
        return;
    }
    const shutter_audio_table_wire_t *tbl = baseline;
    s->stock_crc = tbl->crc32;
    s->stock_count = tbl->sample_count;
    s->has_stock_crc = 1u;
}

static void shutter_audio_clean_dma(const void *buf, uint32_t len)
{
    uintptr_t a = (uintptr_t)buf;
    uintptr_t e = a + len;
    __asm__ volatile("dsb sy" ::: "memory");
    for (a &= ~63ULL; a < e; a += 64ULL) {
        __asm__ volatile("dc cvac, %0" :: "r"(a) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static void shutter_audio_write_slot(uint32_t i, uint64_t ptr, uint32_t bytes)
{
    uintptr_t slot = (uintptr_t)(SHUTTER_DESC_BASE + (uint64_t)i * 0x10ULL);
    *(volatile uint64_t *)slot = ptr;
    *(volatile uint32_t *)(slot + 8u) = bytes;
}

static uint32_t shutter_audio_pad_frames(shutter_audio_state_t *s, uint32_t frames)
{
    uint32_t raw_bytes = frames * 4u;
    uint32_t out_bytes = ((raw_bytes + 191u) / 192u) * 192u;
    if (out_bytes < 192u) {
        out_bytes = 192u;
    }
    if (out_bytes > SHUTTER_PCM_BYTES) {
        out_bytes = SHUTTER_PCM_BYTES;
    }
    if (out_bytes > raw_bytes) {
        memset(((uint8_t *)s->pcm) + raw_bytes, 0, out_bytes - raw_bytes);
    }
    return out_bytes;
}

static int shutter_audio_parse_wav(shutter_audio_state_t *s, const uint8_t *raw, uint32_t fsize,
                                   uint32_t gain_pct, uint32_t *out_bytes_p)
{
    if (fsize < 44u || !sa_fourcc(raw, "RIFF") || !sa_fourcc(raw + 8, "WAVE")) {
        return 0;
    }
    uint32_t channels = 0, rate = 0, bits = 0, data_off = 0, data_size = 0;
    for (uint32_t off = 12u; off + 8u <= fsize;) {
        uint32_t csize = sa_le32(raw + off + 4u);
        uint32_t payload = off + 8u;
        if (csize > fsize - payload) {
            break;
        }
        if (sa_fourcc(raw + off, "fmt ") && csize >= 16u && rate == 0u) {
            if (sa_le16(raw + payload) != 1u) {
                return 0;
            }
            channels = sa_le16(raw + payload + 2u);
            rate = sa_le32(raw + payload + 4u);
            bits = sa_le16(raw + payload + 14u);
        } else if (sa_fourcc(raw + off, "data") && data_off == 0u) {
            data_off = payload;
            data_size = csize;
        }
        uint32_t step = csize + (csize & 1u);
        if (step > fsize - payload) {
            break;
        }
        off = payload + step;
    }
    if ((channels != 1u && channels != 2u) || bits != 16u ||
        rate < 8000u || rate > 48000u || data_off == 0u ||
        data_size == 0u || data_off + data_size > fsize) {
        return 0;
    }
    uint32_t stride = channels * 2u;
    uint32_t in_frames = data_size / stride;
    if (in_frames == 0u) {
        return 0;
    }
    uint32_t out_frames = rate == 48000u ? in_frames :
        (uint32_t)(((uint64_t)in_frames * 48000ULL + rate - 1u) / rate);
    if (out_frames > SHUTTER_PCM_FRAMES) {
        out_frames = SHUTTER_PCM_FRAMES;
    }
    uint32_t fade = out_frames < 32u ? out_frames : 32u;
    for (uint32_t i = 0; i < out_frames; i++) {
        int32_t l, r;
        if (rate == 48000u) {
            const uint8_t *p = raw + data_off + (size_t)i * stride;
            l = sa_s16(p);
            r = channels == 2u ? sa_s16(p + 2u) : l;
        } else {
            uint64_t phase = (uint64_t)i * rate;
            uint32_t idx = (uint32_t)(phase / 48000ULL);
            if (idx >= in_frames) {
                idx = in_frames - 1u;
            }
            int32_t frac = (int32_t)(phase % 48000ULL);
            const uint8_t *p0 = raw + data_off + (size_t)idx * stride;
            const uint8_t *p1 = idx + 1u < in_frames ? p0 + stride : p0;
            int32_t l0 = sa_s16(p0), l1 = sa_s16(p1);
            int32_t r0 = channels == 2u ? sa_s16(p0 + 2u) : l0;
            int32_t r1 = channels == 2u ? sa_s16(p1 + 2u) : l1;
            l = (l0 * (48000 - frac) + l1 * frac) / 48000;
            r = (r0 * (48000 - frac) + r1 * frac) / 48000;
        }
        uint32_t rem = out_frames - 1u - i;
        if (rem < fade && fade > 1u) {
            l = (l * (int32_t)rem) / (int32_t)(fade - 1u);
            r = (r * (int32_t)rem) / (int32_t)(fade - 1u);
        }
        if (gain_pct == 50u) {
            l /= 2;
            r /= 2;
        }
        s->pcm[i * 2u] = (int16_t)l;
        s->pcm[i * 2u + 1u] = (int16_t)r;
    }
    *out_bytes_p = shutter_audio_pad_frames(s, out_frames);
    return 1;
}

static int shutter_audio_load_wav(shutter_audio_state_t *s, uint32_t gain_pct, uint32_t *out_bytes_p)
{
    if (!s->last_wav_path[0]) {
        return 0;
    }
    int32_t fd = f_open(s->last_wav_path, Z63_O_RDONLY);
    if (fd < 0) {
        return 0;
    }
    int64_t fsize = f_seek(fd, 0, Z63_SEEK_END);
    if (fsize < 44 || fsize > (int64_t)SHUTTER_MAX_WAV_FILE || f_seek(fd, 0, Z63_SEEK_SET) != 0) {
        (void)f_close(fd);
        return 0;
    }
    uint8_t *raw = ALLOC((uint32_t)fsize, 0);
    if (!raw) {
        (void)f_close(fd);
        return 0;
    }
    uint32_t got = 0;
    while (got < (uint32_t)fsize) {
        int32_t n = f_read(fd, raw + got, (uint32_t)fsize - got);
        if (n <= 0) {
            break;
        }
        got += (uint32_t)n;
    }
    (void)f_close(fd);
    int ok = got == (uint32_t)fsize ? shutter_audio_parse_wav(s, raw, got, gain_pct, out_bytes_p) : 0;
    FREE(raw);
    return ok;
}

static void shutter_audio_patch_split(int enable)
{
    uint32_t want = enable ? SHUTTER_SPLIT_ORIG : SHUTTER_SPLIT_SINGLE;
    uint32_t next = enable ? SHUTTER_SPLIT_SINGLE : SHUTTER_SPLIT_ORIG;
    if (*(const uint32_t *)SHUTTER_SPLIT_PC == want) {
        *(uint32_t *)(SHUTTER_SPLIT_PC + DELTA) = next;
        z63_c201_cache_sync_exec((void *)(SHUTTER_SPLIT_PC + DELTA), 4);
    }
}

static void shutter_audio_restore(void)
{
    shutter_audio_patch_split(0);
    if (STATE->magic != 0x53565250) {
        return;
    }
    shutter_audio_state_t *s = STATE->shutter_audio;
    if (!s || !ram_ptr_ok(s) || !s->saved || !s->active) {
        return;
    }
    for (uint32_t i = 0; i < SHUTTER_DESC_COUNT; i++) {
        shutter_audio_write_slot(i, s->stock_ptr[i], s->stock_len[i]);
    }
    __asm__ volatile("dsb sy" ::: "memory");
    s->active = 0u;
}

static void shutter_audio_apply(const void *data, size_t len)
{
    if (!data || len != sizeof(shutter_audio_table_wire_t)) {
        return;
    }
    shutter_audio_state_t *s = shutter_audio_ensure();
    if (!s) {
        return;
    }
    if (!s->saved) {
        for (uint32_t i = 0; i < SHUTTER_DESC_COUNT; i++) {
            uintptr_t slot = (uintptr_t)(SHUTTER_DESC_BASE + (uint64_t)i * 0x10ULL);
            uint64_t ptr = *(volatile uint64_t *)slot;
            uint32_t bytes = *(volatile uint32_t *)(slot + 8u);
            if (ptr < 0xa00000000ULL || bytes == 0u || bytes > 0x100000u) {
                return;
            }
            s->stock_ptr[i] = ptr;
            s->stock_len[i] = bytes;
        }
        s->saved = 1u;
    }
    const shutter_audio_table_wire_t *tbl = data;
    int is_stock = (tbl->magic != SHUTTER_AUDIO_MAGIC) ||
        (s->has_stock_crc && tbl->crc32 == s->stock_crc &&
         tbl->sample_count == s->stock_count && tbl->gain_pct == 100u);
    if (is_stock) {
        shutter_audio_restore();
        return;
    }
    uint32_t out_bytes = 0;
    if (tbl->gain_pct == 0u || tbl->sample_count == 0u) {
        memset(s->pcm, 0, SHUTTER_SILENT_BYTES);
        out_bytes = SHUTTER_SILENT_BYTES;
    } else if (!shutter_audio_load_wav(s, tbl->gain_pct, &out_bytes)) {
        uint32_t count = tbl->sample_count > 8000u ? 8000u : tbl->sample_count;
        for (uint32_t i = 0; i < count; i++) {
            int32_t s0 = tbl->samples[i];
            int32_t s1 = (i + 1u < count) ? tbl->samples[i + 1u] : 0;
            int16_t y0 = (int16_t)s0;
            int16_t y1 = (int16_t)((2 * s0 + s1) / 3);
            int16_t y2 = (int16_t)((s0 + 2 * s1) / 3);
            size_t base = (size_t)i * 6u;
            s->pcm[base + 0u] = y0;
            s->pcm[base + 1u] = y0;
            s->pcm[base + 2u] = y1;
            s->pcm[base + 3u] = y1;
            s->pcm[base + 4u] = y2;
            s->pcm[base + 5u] = y2;
        }
        out_bytes = shutter_audio_pad_frames(s, count * 3u);
    }
    shutter_audio_clean_dma(s->pcm, out_bytes);
    shutter_audio_clean_dma(s->silent_pcm, SHUTTER_SILENT_BYTES);
    uint64_t pcm_ptr = (uint64_t)(uintptr_t)s->pcm;
    uint64_t silent_ptr = (uint64_t)(uintptr_t)s->silent_pcm;
    for (uint32_t i = 0; i < SHUTTER_DESC_COUNT; i++) {
        if ((i & 3u) == 2u) {
            shutter_audio_write_slot(i, silent_ptr, SHUTTER_SILENT_BYTES);
        } else {
            shutter_audio_write_slot(i, pcm_ptr, out_bytes);
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    shutter_audio_patch_split(1);
    s->active = 1u;
}

static void shutter_audio_preview(void)
{
    if (STATE->shutter_audio && STATE->shutter_audio->saved && STATE->shutter_audio->active) {
        ((void (*)(void))0x40f895a4ULL)();
    }
}
