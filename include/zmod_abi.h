#ifndef Z6III_RUNTIME_ZMOD_ABI_H
#define Z6III_RUNTIME_ZMOD_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------- */
/* .zmod v1 binary container constants & structures                           */
/* -------------------------------------------------------------------------- */

#define ZMOD_MAGIC              "Z63MOD\0\0"
#define ZMOD_FORMAT_VERSION     1u
#define ZMOD_HEADER_SIZE        128u
#define ZMOD_ABI_VERSION_1      1u
#define ZMOD_ISA_AARCH64        1u

#define ZMOD_KIND_APP           1u  /* Foreground app launched from runtime menu */
#define ZMOD_KIND_EXT           2u  /* Resident extension enabled via whitelist  */

#define ZMOD_SEG_R              1u
#define ZMOD_SEG_W              2u
#define ZMOD_SEG_X              4u
#define ZMOD_SEG_VALID_MASK     (ZMOD_SEG_R | ZMOD_SEG_W | ZMOD_SEG_X)

#define ZMOD_RELOC_RELATIVE64   1u

#define ZMOD_MAX_SEGMENTS       4u
#define ZMOD_MAX_RELOCS         1024u
#define ZMOD_PAGE_SIZE          4096u
#define ZMOD_MAX_FILE_SIZE      (1024u * 1024u)       /* 1 MiB */
#define ZMOD_MAX_IMAGE_SIZE     (4u * 1024u * 1024u)  /* 4 MiB */
#define ZMOD_MIN_STACK_SIZE     (8u * 1024u)          /* 8 KiB */
#define ZMOD_MAX_STACK_SIZE     (256u * 1024u)        /* 256 KiB */

/* Capability bitmap (required_caps / api->caps) */
#define ZMOD_CAP_LOG            (1ULL << 0)  /* Card log writer                */
#define ZMOD_CAP_MEM            (1ULL << 1)  /* RAM alloc + cache maintenance  */
#define ZMOD_CAP_CARD_FS        (1ULL << 2)  /* Sandboxed NikonRuntime/ card file I/O */
#define ZMOD_CAP_TASKS          (1ULL << 3)  /* Sleep / mutex / worker task    */
#define ZMOD_CAP_UI_MENU        (1ULL << 4)  /* Runtime extension menu & input */
#define ZMOD_CAP_OVERLAY        (1ULL << 5)  /* Display overlay submission     */
#define ZMOD_CAP_RAM_TABLE      (1ULL << 6)  /* Guarded RAM table read/write   */
#define ZMOD_CAP_SENSOR         (1ULL << 7)  /* Orientation / horizon / rec    */
#define ZMOD_CAP_MEDIA_META     (1ULL << 8)  /* Guarded in-place DCIM metadata */

#define Z63_CAP_BLE (UINT64_C(1) << 9)
#define ZMOD_CAP_BLE Z63_CAP_BLE
#define Z63_BLE_ABI_V1 1u
#define Z63_BLE_ADV_MAX 24u
#define Z63_BLE_AD_MAX 31u

typedef struct zmod_header {
    char     magic[8];              /* 0x00: "Z63MOD\0\0"                    */
    uint16_t format_version;        /* 0x08: 1                               */
    uint16_t header_size;           /* 0x0A: 128                             */
    uint16_t abi_version;           /* 0x0C: minimum z63_api_t version       */
    uint16_t isa;                   /* 0x0E: 1 (AArch64)                     */
    uint16_t kind;                  /* 0x10: ZMOD_KIND_APP or ZMOD_KIND_EXT  */
    uint16_t segment_count;         /* 0x12: 1..4                            */
    uint32_t reloc_count;           /* 0x14: 0..1024                         */
    uint8_t  target_fw_sha256[32];  /* 0x18: bound target firmware SHA-256   */
    uint8_t  body_sha256[32];       /* 0x38: SHA-256 of [128, total_file)    */
    uint32_t total_file_size;       /* 0x58: exact .zmod file size           */
    uint32_t loaded_image_size;     /* 0x5C: page-aligned RAM image size     */
    uint32_t entry_offset;          /* 0x60: 4B-aligned entry in RX file seg */
    uint32_t stack_size;            /* 0x64: 4KiB-aligned 8KiB..256KiB       */
    uint64_t required_caps;         /* 0x68: required ZMOD_CAP_* bits        */
    uint8_t  reserved[16];          /* 0x70: must be all zero                */
} zmod_header_t;

typedef struct zmod_segment {
    uint32_t mem_offset;
    uint32_t file_offset;
    uint32_t file_size;
    uint32_t mem_size;
    uint32_t flags;
    uint32_t align;
} zmod_segment_t;

typedef struct zmod_reloc {
    uint32_t dest_offset;
    uint32_t reloc_type;
    uint64_t target_offset;
} zmod_reloc_t;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(zmod_header_t) == 128, "zmod_header_t must be 128 bytes");
_Static_assert(sizeof(zmod_segment_t) == 24, "zmod_segment_t must be 24 bytes");
_Static_assert(sizeof(zmod_reloc_t) == 16, "zmod_reloc_t must be 16 bytes");
#endif

/* -------------------------------------------------------------------------- */
/* Versioned C ABI service table (append-only across ABI revisions)           */
/* -------------------------------------------------------------------------- */

typedef enum z63_status {
    Z63_OK              = 0,
    Z63_ERR_INVALID     = -1,
    Z63_ERR_UNSUPPORTED = -2,
    Z63_ERR_NOMEM       = -3,
    Z63_ERR_IO          = -4,
    Z63_ERR_BUSY        = -5,
    Z63_ERR_DENIED      = -6,
    Z63_ERR_MISMATCH    = -7,
    Z63_ERR_UNAVAILABLE = -8
} z63_status_t;

typedef struct z63_mod_ctx {
    uint32_t struct_size;
    uint32_t instance_id;
    uint32_t kind;
    uint32_t flags;
    const char *module_name;
    const char *data_dir;   /* Sandboxed card directory, e.g. "NikonRuntime/data/<id>" */
} z63_mod_ctx_t;

/* Explicit unload dispatch for resident hosts. Call before releasing the image. */
#define Z63_MOD_FLAG_UNLOAD 1u

/* Guarded framing-grid selection record. */
#define Z63_TABLE_GRID_UNLOCK 20u

/* File open modes & seek origins */
#define Z63_O_RDONLY            0x01u
#define Z63_O_WRONLY            0x02u
#define Z63_O_RDWR              0x03u
#define Z63_O_CREAT             0x04u
#define Z63_O_TRUNC             0x08u
#define Z63_O_APPEND            0x10u

#define Z63_SEEK_SET            0u
#define Z63_SEEK_CUR            1u
#define Z63_SEEK_END            2u

/* Directory entry (sandboxed under NikonRuntime/) */
#define Z63_DIR_ENTRY_FILE      1u
#define Z63_DIR_ENTRY_DIR       2u

typedef struct z63_dir_entry {
    char     name[64];
    uint32_t type;          /* Z63_DIR_ENTRY_FILE or Z63_DIR_ENTRY_DIR */
    uint32_t size_bytes;
} z63_dir_entry_t;

/* Standalone runtime extension menu & input events */
#define Z63_KEY_NONE            0u
#define Z63_KEY_UP              1u
#define Z63_KEY_DOWN            2u
#define Z63_KEY_LEFT            3u
#define Z63_KEY_RIGHT           4u
#define Z63_KEY_OK              5u
#define Z63_KEY_BACK            6u
#define Z63_KEY_MENU            7u

typedef struct z63_input_event {
    uint32_t key;           /* Z63_KEY_* */
    uint32_t pressed;       /* 1 = press, 0 = release */
    uint64_t timestamp_ms;
} z63_input_event_t;

#define Z63_MENU_MAX_OPTIONS    16u

typedef struct z63_menu_item {
    const char *id;         /* Stable ASCII key, e.g. "video_orient.mode" */
    const char *label;      /* Short display label, e.g. "Video Auto-Rotate" */
    uint32_t    option_count; /* 0 = action trigger, 2..16 = cycle selector */
    uint32_t    current_value;
    const char *const *option_labels; /* Array of option_count strings, or NULL */
    void (*on_change)(uint32_t new_value, void *user_ctx);
    void *user_ctx;
} z63_menu_item_t;

/* Native video surfaces share the selected value of a registered menu item. */
#define Z63_VIDEO_UI_FRAME_LIST     (1u << 0)
#define Z63_VIDEO_UI_FRAME_SUMMARY  (1u << 1)
#define Z63_VIDEO_UI_QUICK_TILE     (1u << 2)
#define Z63_VIDEO_UI_QUICK_PICKER   (1u << 3)
#define Z63_VIDEO_UI_STANDBY        (1u << 4)

typedef struct z63_ui_icon {
    const uint8_t *png;
    uint32_t png_size;
} z63_ui_icon_t;

typedef struct z63_video_ui_option {
    uint32_t value;       /* Value passed to the registered menu item's on_change */
    uint32_t icon_index;  /* Index within this registration's icon array */
    uint32_t codec;       /* Generic video codec: 0 RAW, 1 H.265, 2 ProRes */
    const char *label;    /* Copied ASCII picker title */
} z63_video_ui_option_t;

typedef struct z63_video_ui_registration {
    uint32_t struct_size;
    uint32_t surfaces;    /* Z63_VIDEO_UI_* mask */
    const char *menu_id;
    const z63_ui_icon_t *icons;
    uint32_t icon_count;
    const z63_video_ui_option_t *options;
    uint32_t option_count;
    uint32_t (*get_selected_value)(void); /* Unlisted value selects stock presentation */
    uint32_t stock_value; /* Passed to on_change before selecting a stock row */
} z63_video_ui_registration_t;

typedef z63_status_t (*z63_video_ui_register_fn)(const z63_video_ui_registration_t *registration);

/* Optional generic native lists. Registration copies text and rows before
 * returning. Modules own navigation/content; providers own native widgets.
 * Select callbacks run synchronously in serialized native UI task context. */
#define Z63_NATIVE_LIST_BROWSER_ROOT 0u
#define Z63_NATIVE_LIST_BROWSER_CHILD 1u
#define Z63_NATIVE_LIST_MAX_ROWS 32u
typedef struct z63_native_list_registration {
    uint32_t struct_size;
    uint32_t slot;
    const char *title;
    const char *const *labels;
    uint32_t count;
    void (*on_select)(uint32_t row, void *user_ctx);
    void *user_ctx;
} z63_native_list_registration_t;

/* Native framing lists: plugin owns option ordering and extension rules.
 * stock_rows[mode][i] is the source stock row, or UINT32_MAX for an extension.
 * preview_kind indexes the host's stock framing resource set. */
typedef struct z63_grid_ui_registration {
    uint32_t struct_size;
    const char *menu_ids[2];
    const char *const *labels;
    uint32_t count;
    const uint32_t *stock_rows[2];
    const uint32_t *preview_kind;
    uint32_t (*get_selected)(uint32_t mode);
} z63_grid_ui_registration_t;

/* Generic native enum surfaces. Modules own all labels, value maps and
 * selection rules; the Port translates only stock resources and events. */
#define Z63_NATIVE_ENUM_SHUTTER_TYPE 0u
#define Z63_NATIVE_ENUM_VIDEO_RAW 1u
#define Z63_NATIVE_ENUM_VIDEO_H265 2u
#define Z63_NATIVE_ENUM_VIDEO_PRORES 3u
#define Z63_NATIVE_ENUM_VIDEO_TONE 4u
typedef struct z63_native_enum_registration {
    uint32_t struct_size;
    uint32_t target;
    uint32_t count;
    const char *const *labels;
    const int16_t *source_rows;
    const uint32_t *values;
    uint32_t (*get_selected)(void *user_ctx);
    void (*on_select)(uint32_t value, void *user_ctx);
    void *user_ctx;
    const char *title;
    const char *const *summary_labels;
    uint32_t parent_row_mask;
    uint32_t followup_row_mask;
    const char *menu_id;
} z63_native_enum_registration_t;

/* Display overlay framebuffer descriptor */
#define Z63_PIXFMT_RGBA8888     1u  /* 4 bytes/pixel: R, G, B, A */

typedef struct z63_fb_info {
    uint8_t *pixels;
    uint32_t width;
    uint32_t height;
    uint32_t stride_bytes;
    uint32_t pixel_format;  /* Z63_PIXFMT_RGBA8888 */
} z63_fb_info_t;

/* Camera recording state reported by ZMOD_CAP_SENSOR */
#define Z63_REC_IDLE            0u
#define Z63_REC_ACTIVE          1u
#define Z63_REC_FINALIZED       2u

/* BLE v1: serialized host task context only. Observe existing stock reports;
 * never starts radio scanning. All buffers are copied before return. */
typedef uint32_t z63_ble_handle_t;
/* adv flags: default is ADV_NONCONN_IND (controller min interval 100ms).
 * CONNECTABLE uses ADV_IND, which allows intervals down to 20ms. */
#define Z63_BLE_ADV_F_CONNECTABLE 0x1u
typedef struct z63_ble_adv_req {
    uint32_t struct_size, flags, interval_us;
    uint16_t company_id;
    uint8_t payload_len, reserved;
    uint8_t payload[24];
} z63_ble_adv_req_t;
#define Z63_BLE_FILTER_ANY 1u /* explicit wildcard; all-zero address alone is exact */
typedef struct z63_ble_scan_filter {
    uint32_t struct_size;
    uint8_t addr[6], addr_type, flags;
    uint32_t reserved;
} z63_ble_scan_filter_t;
typedef struct z63_ble_report {
    uint64_t timestamp_us;
    uint32_t sequence, dropped;
    uint8_t addr[6], addr_type, event_type;
    int8_t rssi_dbm;
    uint8_t ad_len;
    uint16_t flags;
    uint8_t ad[31], reserved[5];
} z63_ble_report_t;
/* Opaque host-issued session, not a module-selected instance ID. It is valid
 * only until host unload. No plugin callback pointers are retained. */
typedef struct z63_ble_ops {
    uint32_t struct_size, abi_version;
    z63_status_t (*adv_set)(void *, const z63_ble_adv_req_t *);
    z63_status_t (*adv_stop)(void *);
    z63_status_t (*scan_register)(void *, const z63_ble_scan_filter_t *, z63_ble_handle_t *);
    z63_status_t (*scan_unregister)(void *, z63_ble_handle_t);
    z63_status_t (*scan_read)(void *, z63_ble_handle_t, z63_ble_report_t *, uint32_t, uint32_t *);
} z63_ble_ops_t;
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(z63_ble_adv_req_t) == 40, "BLE request ABI");
_Static_assert(sizeof(z63_ble_scan_filter_t) == 16, "BLE filter ABI");
_Static_assert(sizeof(z63_ble_report_t) == 64, "BLE report ABI");
#endif

/* A validated Z6G fix in signed degrees × 10^7, metres and Unix seconds. */
typedef struct {
    int32_t lat_e7, lon_e7, altitude_m;
    uint32_t utc;
} z63_gps_fix_t;

/* STA requests are copied synchronously. Completion is reported by status. */
#define Z63_WIFI_SSID_MAX 32u
#define Z63_WIFI_PASS_MAX 64u
typedef enum { Z63_WIFI_OPEN, Z63_WIFI_WPA, Z63_WIFI_WPA2, Z63_WIFI_WEP } z63_wifi_auth_t;
typedef enum { Z63_WIFI_IDLE, Z63_WIFI_CONNECTING, Z63_WIFI_CONNECTED } z63_wifi_state_t;
typedef struct {
    uint32_t state;
    char ssid[Z63_WIFI_SSID_MAX + 1];
} z63_wifi_status_t;
typedef struct {
    z63_status_t (*connect)(const char *ssid, uint32_t auth, const char *pass, uint32_t hidden);
    z63_status_t (*disconnect)(void);
    z63_status_t (*get_status)(z63_wifi_status_t *out);
} z63_wifi_ops_t;

typedef struct z63_api {
    /* Header & identity */
    uint32_t abi_version;
    uint32_t struct_size;
    uint64_t caps;
    const uint8_t *fw_sha256;

    /* 1. Card logging */
    z63_status_t (*log_write)(uint32_t level, const char *tag, const char *msg);

    /* 2. Memory & cache maintenance */
    void *(*alloc_rw)(size_t size, size_t align);
    void  (*free_rw)(void *ptr);
    void  (*cache_sync_exec)(void *addr, size_t size);

    /* 3. Sandboxed card file I/O (restricted to NikonRuntime/) */
    int32_t (*file_open)(const char *rel_path, uint32_t mode);
    int32_t (*file_read)(int32_t fd, void *buf, size_t len);
    int32_t (*file_write)(int32_t fd, const void *buf, size_t len);
    z63_status_t (*file_close)(int32_t fd);

    /* 4. Tasks & timing */
    void (*sleep_ms)(uint32_t ms);
    uint64_t (*uptime_ms)(void);

    /* 5. Guarded RAM table patch (CRC/fingerprint-checked, RAM-only, volatile) */
    z63_status_t (*ram_table_write)(
        uint32_t table_id,
        uint32_t offset,
        const void *expected_orig,
        const void *new_data,
        size_t len
    );

    /* 6. Sandboxed card file seek & read-only directory listing (ZMOD_CAP_CARD_FS) */
    int64_t (*file_seek)(int32_t fd, int64_t offset, uint32_t whence);
    int32_t (*dir_open)(const char *rel_path);
    z63_status_t (*dir_read)(int32_t dir_fd, z63_dir_entry_t *out_entry);
    z63_status_t (*dir_close)(int32_t dir_fd);

    /* 7. Standalone runtime extension menu & input (ZMOD_CAP_UI_MENU) */
    z63_status_t (*menu_register_item)(const z63_menu_item_t *item);
    z63_status_t (*menu_poll_event)(z63_input_event_t *out_ev);

    /* 8. Display overlay surface (ZMOD_CAP_OVERLAY) */
    z63_status_t (*overlay_get_fb)(z63_fb_info_t *out_fb);
    z63_status_t (*overlay_commit)(void);

    /* 9. Orientation, virtual horizon & recording state (ZMOD_CAP_SENSOR) */
    z63_status_t (*sensor_get_orientation_deg)(int32_t *out_deg);
    z63_status_t (*sensor_get_horizon)(int32_t *out_roll_mdeg, int32_t *out_pitch_mdeg);
    z63_status_t (*sensor_get_rec_state)(uint32_t *out_state, char *out_clip_rel_path, size_t path_cap);

    /* 10. Guarded in-place DCIM media metadata read / CAS-patch (ZMOD_CAP_MEDIA_META) */
    int32_t (*media_pread)(const char *dcim_rel_path, uint64_t offset, void *buf, size_t len);
    z63_status_t (*media_pwrite_cas)(
        const char *dcim_rel_path,
        uint64_t offset,
        const void *expected_orig,
        const void *new_data,
        size_t len
    );
    /* Optional ABI v1 tail; check struct_size before accessing. Guarded snapshot,
     * same RAM_TABLE capability and table allowlist as compare-and-write. */
    z63_status_t (*ram_table_read)(uint32_t table_id, uint32_t offset, void *out, size_t len);
    /* Optional ABI-v1 language service tail. All callbacks run in serialized task
     * context; never interrupt context. Host owns locking and native bindings.
     * Snapshot reads FLASH, not the mutable RAM cache. Persist must CAS the flash
     * flag, finish the flush, and verify media before returning OK. A notification
     * or queued write alone MUST return UNSUPPORTED until completion is bound.
     * info returns bounded record size, logical flag index, and stable comparison
     * prefix (excluding host-managed checksum trailers); no physical mapping
     * is exposed to modules. Restore writes only the flag, preserving other data. */
    z63_status_t (*language_refresh)(void);
    z63_status_t (*snor_rec8_info)(uint32_t *size, uint32_t *flag_index, uint32_t *stable_prefix);
    z63_status_t (*snor_rec8_read)(uint32_t offset, void *out, size_t len);
    z63_status_t (*snor_rec8_persist_flag)(uint8_t expected, uint8_t value);
    /* Optional UI_MENU tail. The provider copies the complete registration
     * synchronously and publishes it only if module initialization commits. */
    z63_video_ui_register_fn video_ui_register;
    /* Optional RAM_TABLE tail. Define a private session record synchronously;
     * baseline bytes belong to the module, never to a firmware adapter. */
    z63_status_t (*session_record_define)(uint32_t id, const void *baseline, size_t len);
    z63_status_t (*native_list_register)(const z63_native_list_registration_t *);
    z63_status_t (*native_list_open)(uint32_t slot);
    z63_status_t (*grid_ui_register)(const z63_grid_ui_registration_t *);
    z63_status_t (*native_enum_register)(const z63_native_enum_registration_t *);
    /* Optional append-only v1 tail; check struct_size before access. */
    const z63_ble_ops_t *ble;
    void *ble_session;
    /* Optional read-only NOR tail (ABI v1). Check struct_size before access.
     * Gated by CARD_FS | OVERLAY. Returns exactly len or a negative error.
     * Host validates destination ownership, bounds, mapping and read session.
     * No erase/program/controller-mode operation is exposed. */
    int32_t (*nor_read)(uint64_t offset, void *buf, size_t len);
    /* UI_MENU | CARD_FS | OVERLAY: queue pinned code on the host task;
     * never execute a long backup inside a native GUI callback. */
    z63_status_t (*menu_defer)(void (*action)(void *), void *ctx);
    /* Append-only ABI v1 read-only NAND tail. CARD_FS | OVERLAY required.
     * Returns exactly len or negative error; host owns bounds/cache/session.
     * Source semantics belong to the port; no erase/program API is exposed. */
    int32_t (*nand_read)(uint64_t offset, void *buf, size_t len);
    /* Optional BLE tail. Call on the deferred task with a bound scan.
     * A NULL fix withdraws this session's publication. Success on submission
     * means the provider attempted delivery, which may complete asynchronously. */
    z63_status_t (*ble_gps_publish)(void *session, z63_ble_handle_t scan,
                                    const z63_gps_fix_t *fix);
    /* Optional v1 tail: OVERLAY, read-only bounded live-view snapshot. */
    z63_status_t (*liveview_read_luma)(uint8_t *, uint32_t, uint32_t, uint32_t *, uint32_t *);
    /* UI_MENU: serialized, bounded periodic work. NULL callback cancels ctx
     * synchronously; images must cancel before unload. Registration is copied. */
    z63_status_t (*task_poll_register)(void (*callback)(void *), void *ctx, uint32_t interval_ms);
} z63_api_t;

/* One virtual release option backed by the stock single-frame mode. */
typedef struct z63_release_option {
    const char *label;
    void (*on_select)(void *ctx, uint32_t selected);
    void *ctx;
} z63_release_option_t;

typedef struct z63_release_ui_ops {
    z63_status_t (*attach)(const z63_release_option_t *option);
    z63_status_t (*select)(const z63_release_option_t *option, uint32_t selected);
    z63_status_t (*detach)(const z63_release_option_t *option);
} z63_release_ui_ops_t;

/* Diagnostic capture service, available only to CARD_FS + MEM + UI_MENU.
 * The HEVC buffer starts with little-endian JPEG and hvcC byte lengths,
 * 30 sample sizes, then 512 bytes of hvcC storage and the access units.
 * Samples use four-byte NAL lengths, 20 fps, and a leading IDR.
 * The still buffer is a complete JPEG of the same live-view snapshot. */
#define Z63_CAPTURE_DIAG_FRAMES 30u
#define Z63_CAPTURE_DIAG_CONFIG 512u
#define Z63_CAPTURE_DIAG_PCM_BYTES(frames) ((frames) * 4800u)
typedef struct z63_capture_diag_ops {
    z63_status_t (*shutter_sequence)(uint32_t *);
    z63_status_t (*encode)(uint32_t width, uint32_t height, uint32_t frames,
                           void *hevc, void *jpeg, uint32_t capacity);
    /* kind: 0 JPEG, 1 MOV, 2 Motion Photo JPEG. */
    int32_t (*open_dcim)(uint32_t slot, uint32_t kind, uint32_t write);
    z63_status_t (*remove_dcim)(uint32_t slot, uint32_t kind);
} z63_capture_diag_ops_t;

/* QEMU-only HSFC diagnostic DMA. All sizes are fixed by the mailbox ABI. */
#define Z63_HSFC_DIAG_RAW_CAP  (64u * 1024u)
static inline uint32_t z63_hsfc_diag_jpeg_capacity(unsigned index)
{
    /* VGA, FHD, full JpgFromRaw, user JPEG. Total scratch is 7 MiB. */
    return index == 0 ? 256u * 1024u : index == 1 ? 768u * 1024u :
           index < 4 ? 3u * 1024u * 1024u : 0;
}
typedef struct z63_hsfc_diag_settings {
    uint32_t mode, format, raw_only, jpeg_grade, jpeg_star;
} z63_hsfc_diag_settings_t;

typedef struct z63_hsfc_diag_result {
    uint32_t raw_size, jpeg_sizes[4];
    uint16_t black[4];
    uint8_t nef_info[36];
} z63_hsfc_diag_result_t;

typedef struct z63_hsfc_diag_ops {
    void **session; /* Plugin-owned allocation, retained for synchronous unload. */
    z63_status_t (*shutter_sequence)(uint32_t *sequence);
    z63_status_t (*settings)(z63_hsfc_diag_settings_t *settings);
    z63_status_t (*encode)(const z63_hsfc_diag_settings_t *, void *raw,
                           void *const jpeg[4], z63_hsfc_diag_result_t *);
    int32_t (*open)(uint32_t slot, uint32_t jpeg, uint32_t temporary);
    z63_status_t (*publish)(uint32_t slot, uint32_t jpeg);
    z63_status_t (*remove)(uint32_t slot, uint32_t jpeg, uint32_t temporary);
} z63_hsfc_diag_ops_t;

/* Opt-in QEMU movie capture. Output layout is the capture table above,
 * with a zero JPEG size and Z63_CAPTURE_DIAG_FRAMES HEVC samples.
 * UI_MENU publishes the settings setters. The remaining operations also
 * require MEM and CARD_FS and are NULL in the settings-only view. */
#define Z63_MOVIE_DIAG_CAPACITY (4u * 1024u * 1024u)
typedef struct z63_movie_diag_ops {
    void (*set_hevc_rate)(uint32_t kbps);
    void (*set_track_matrix)(const uint8_t matrix[36]);
    z63_status_t (*trigger)(uint32_t *sequence, uint32_t *video_mode);
    z63_status_t (*encode)(uint32_t width, uint32_t height, uint32_t fps,
                           void *output, uint8_t track_matrix[36]);
    int32_t (*open)(uint32_t slot, uint32_t staging);
    z63_status_t (*finish)(uint32_t slot, uint32_t publish);
} z63_movie_diag_ops_t;

/* Serialized, pre-mux video events. Pose is clockwise degrees or -1 if unknown.
 * The provider hands out a private writable 36-byte video matrix only. */
typedef struct {
    z63_status_t (*attach)(void (*sample)(uintptr_t, uint32_t, int32_t),
                           void (*matrix)(uintptr_t, uint8_t *, uint32_t, uint32_t),
                           void (*close)(uintptr_t));
    z63_status_t (*detach)(void);
} z63_writer_service_t;

/* Optional append-only v1 extension. The base prefix retains its original
 * size in fixed Loader-owned metadata. Providers publish this larger view
 * through base.struct_size; modules may access only the advertised fields. */
typedef struct z63_api_extended {
    z63_api_t base;
    /* Optional service advertised by a non-NULL ops pointer. */
    const z63_wifi_ops_t *wifi_sta;
    /* RAM_TABLE: atomically remove an explicitly defined session record. */
    z63_status_t (*session_record_remove)(uint32_t id, const void *expected, size_t len);
    /* UI_MENU: reports whether this registered native list is on screen. */
    z63_status_t (*native_list_is_open)(uint32_t slot, uint32_t *open);
    /* UI_MENU: withdraw a menu registration with matching callback and context.
     * Serialized with menu dispatch. Returns BUSY while its list is active. */
    z63_status_t (*menu_unregister_item)(const z63_menu_item_t *);
    const z63_release_ui_ops_t *release_ui;
    const z63_capture_diag_ops_t *capture_diag;
    const z63_hsfc_diag_ops_t *hsfc_diag;
    const z63_movie_diag_ops_t *movie_diag;
    /* QEMU Live Photo with 2400 mono s16le frames per 20 fps video frame.
     * pcm points to Z63_CAPTURE_DIAG_PCM_BYTES(frames) writable bytes. */
    z63_status_t (*capture_diag_encode_pcm)(uint32_t width, uint32_t height,
                                           uint32_t frames, void *hevc, void *jpeg,
                                           uint32_t capacity, void *pcm);
    const struct z63_ptp_debug_ops *ptp_debug;
    /* Optional continuous capture service, callbacks serialized on media worker. */
    const struct z63_live_service *live;
    const z63_writer_service_t *video_writer;
} z63_api_extended_t;

typedef struct { uint16_t opcode, param_count; uint32_t transaction_id; uint32_t params[5]; } z63_ptp_req_t;
typedef struct { uint16_t resp_code, resp_param_count; uint32_t resp_params[5]; uint32_t data_len, data_cap; void *data_buf; } z63_ptp_resp_t;
typedef struct {
    uint64_t magic; int32_t boot_rc; uint8_t drive, short_names; uint16_t reserved;
    uint32_t boot_state, maps; uint64_t loader_pte, ttbr; uint32_t executions; int32_t entry_rc[30];
} z63_ptp_board_status_t;
typedef z63_status_t (*z63_ptp_handler_fn)(const z63_ptp_req_t *, z63_ptp_resp_t *, void *);
typedef struct z63_ptp_debug_ops {
    z63_status_t (*register_handler)(uint16_t, uint16_t, z63_ptp_handler_fn, void *);
    z63_status_t (*read_log_ring)(uint32_t *, void *, uint32_t, uint32_t *);
    z63_status_t (*read_board_status)(z63_ptp_board_status_t *);
    z63_status_t (*read_mem_checked)(uint64_t, void *, uint32_t);
    z63_status_t (*card_push)(const z63_ptp_req_t *, z63_ptp_resp_t *);
} z63_ptp_debug_ops_t;

static inline const z63_ptp_debug_ops_t *z63_ptp_debug(const z63_api_t *api)
{
    if (!api || api->struct_size < offsetof(z63_api_extended_t, ptp_debug) + sizeof(const z63_ptp_debug_ops_t *)) return NULL;
    return ((const z63_api_extended_t *)api)->ptp_debug;
}

static inline const z63_movie_diag_ops_t *z63_movie_diag(const z63_api_t *api)
{
    if (api->struct_size < offsetof(z63_api_extended_t, movie_diag) +
                           sizeof(const z63_movie_diag_ops_t *))
        return NULL;
    return ((const z63_api_extended_t *)api)->movie_diag;
}

/* Required entry symbol signature for all .zmod modules */
typedef int (*zmod_entry_fn)(const z63_api_t *api, const z63_mod_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* Z6III_RUNTIME_ZMOD_ABI_H */
