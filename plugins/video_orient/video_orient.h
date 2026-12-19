#ifndef Z6III_RUNTIME_VIDEO_ORIENT_H
#define Z6III_RUNTIME_VIDEO_ORIENT_H

#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Required capabilities for video_orient.zmod (0x195) */
#define Z63_VORIENT_MENU_CAPS (ZMOD_CAP_LOG | ZMOD_CAP_CARD_FS | ZMOD_CAP_UI_MENU)
#define Z63_VORIENT_REQUIRED_CAPS ( \
    ZMOD_CAP_LOG        | \
    ZMOD_CAP_CARD_FS    | \
    ZMOD_CAP_UI_MENU    | \
    ZMOD_CAP_SENSOR     | \
    ZMOD_CAP_MEDIA_META   \
)

#define Z63_VORIENT_MENU_ID             "video_orient.mode"
#define Z63_VORIENT_MENU_LABEL          "视频旋转标记"
#define Z63_VORIENT_CONFIG_PATH         "NikonRuntime/data/video_orient/config.ini"

/* ISO/IEC 14496-12 §8.3.2.2 tkhd payload offsets & sizes */
#define Z63_VORIENT_MATRIX_BYTES        36u
#define Z63_VORIENT_TKHD_V0_MIN_PAYLOAD 84u
#define Z63_VORIENT_TKHD_V1_MIN_PAYLOAD 96u
#define Z63_VORIENT_TKHD_V0_MATRIX_OFF  40u
#define Z63_VORIENT_TKHD_V1_MATRIX_OFF  52u
#define Z63_VORIENT_HDLR_MIN_PAYLOAD    24u
#define Z63_VORIENT_HDLR_TYPE_OFF       8u

#define Z63_VORIENT_MAX_VIDEO_TRACKS    8u
#define Z63_VORIENT_MAX_BOX_ITERS       256u

typedef enum z63_video_orient_mode {
    Z63_VORIENT_MODE_OFF            = 0u,
    Z63_VORIENT_MODE_AUTO_REC_START = 1u,
    Z63_VORIENT_MODE_FORCE_90_CW    = 2u,
    Z63_VORIENT_MODE_FORCE_270_CW   = 3u,
    Z63_VORIENT_MODE_FORCE_180      = 4u,
    Z63_VORIENT_MODE_COUNT          = 5u
} z63_video_orient_mode_t;

typedef struct z63_video_orient_state {
    const z63_api_t *api;
    uint32_t mode;                  /* z63_video_orient_mode_t (0..4)          */
    uint32_t prev_rec_state;        /* Z63_REC_IDLE / ACTIVE / FINALIZED       */
    int32_t  locked_deg;            /* Orientation locked at IDLE -> ACTIVE    */
    uint32_t has_locked_deg;        /* 1 if locked_deg is valid for active rec */
    int32_t  last_applied_deg;      /* Last rotation applied/checked on clip   */
    uint32_t clips_processed;       /* Count of finalized clips processed      */
    uint32_t tracks_patched;        /* Count of video tracks written via CAS   */
    uint32_t polling;
    char active_path[256];
    char     last_finalized_path[256];
} z63_video_orient_state_t;

/* Encode the 36-byte (9 x big-endian int32) QuickTime / ISO 14496-12 display
 * matrix for 0, 90, 180, or 270 degrees clockwise rotation. */
z63_status_t z63_video_orient_encode_matrix(
    int32_t rotation_deg,
    uint8_t out_matrix[Z63_VORIENT_MATRIX_BYTES]
);

/* Decode a 36-byte big-endian tkhd matrix into 0, 90, 180, or 270 degrees CW. */
z63_status_t z63_video_orient_decode_matrix_deg(
    const uint8_t matrix[Z63_VORIENT_MATRIX_BYTES],
    int32_t *out_deg
);

/* Load or save the persistent menu mode in NikonRuntime/data/video_orient/config.ini. */
z63_status_t z63_video_orient_load_config(const z63_api_t *api, uint32_t *out_mode);
z63_status_t z63_video_orient_save_config(const z63_api_t *api, uint32_t mode);

/* Parse an MP4/MOV file in DCIM/ via api->media_pread, locate all 'vide' tracks
 * inside 'moov' (supporting 32-bit, 64-bit largesize, and size==0 boxes, moov at
 * start or end, and tkhd v0/v1), and patch their 36-byte display matrices in-place
 * via api->media_pwrite_cas. Never touches 'soun'/'tmcd' tracks or alters file size. */
z63_status_t z63_video_orient_patch_clip(
    const z63_api_t *api,
    const char *dcim_rel_path,
    int32_t rotation_deg,
    uint32_t *out_patched_tracks
);

/* Initialize plugin state, load config.ini, and register the runtime menu item. */
z63_status_t z63_video_orient_init(
    const z63_api_t *api,
    z63_video_orient_state_t *st
);

/* Execute one poll step of the recording-start orientation lock state machine. */
z63_status_t z63_video_orient_step(
    const z63_api_t *api,
    z63_video_orient_state_t *st
);

/* Freestanding .zmod v1 entry point */
int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* Z6III_RUNTIME_VIDEO_ORIENT_H */
