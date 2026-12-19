#ifndef Z63_SHUTTER_SOUND_H
#define Z63_SHUTTER_SOUND_H

#include "zmod_abi.h"

#define Z63_TABLE_AUDIO_SHUTTER 15u
#define Z63_SHUTTER_AUDIO_MAGIC 0x4133365Au
#define Z63_SHUTTER_RATE 16000u
#define Z63_SHUTTER_MAX_SAMPLES 8000u
#define Z63_SHUTTER_MAX_WAV (256u * 1024u)
#define Z63_SHUTTER_REQUIRED_CAPS (ZMOD_CAP_LOG | ZMOD_CAP_CARD_FS | ZMOD_CAP_UI_MENU | ZMOD_CAP_RAM_TABLE)

typedef enum {
    Z63_SHUTTER_STOCK,
    Z63_SHUTTER_QUIET,
    Z63_SHUTTER_NORMAL,
    Z63_SHUTTER_SILENT
} z63_shutter_mode_t;

typedef struct {
    uint32_t magic;
    uint32_t sample_rate;
    uint32_t sample_count;
    uint32_t gain_pct;
    uint32_t crc32; /* IEEE CRC-32 of all 8000 sample slots encoded little-endian. */
    int16_t samples[Z63_SHUTTER_MAX_SAMPLES];
} z63_shutter_audio_table_t;

_Static_assert(sizeof(z63_shutter_audio_table_t) == 16020, "Audio table layout");

/* Parse a complete WAV for Quiet or Normal, or synthesize zeros for Silent. */
z63_status_t z63_shutter_parse_wav(const uint8_t *wav, size_t len, z63_shutter_mode_t mode,
                                  z63_shutter_audio_table_t *out);

/* After entry, the platform supplies a trusted copy of the original table.
 * Bind applies the saved mode and can be retried after failure. The platform
 * keeps the module resident and serializes binding and menu callbacks.
 */
z63_status_t z63_shutter_bind(const z63_shutter_audio_table_t *expected_orig);
int z63_shutter_sound_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx);

#endif
