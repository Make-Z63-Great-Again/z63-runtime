#ifndef Z63_CORE_RUNTIME_H
#define Z63_CORE_RUNTIME_H
/* Zero-global runtime context + capability-gated z63_api_t v1 builder + guarded RAM table writes.
 * z63_api_t carries no user-context pointer (ABI v1), so host-supplied callbacks are bound by
 * the host port; the core only decides WHICH callbacks a module may see. Denied slots get
 * const deny-stubs (never NULL). */
#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

#define Z63_RT_TABLE_WRITABLE 1u

typedef struct z63_ram_table {
    uint32_t table_id;
    uint8_t *base;
    uint32_t size;
    uint32_t flags;  /* Z63_RT_TABLE_WRITABLE required for writes */
} z63_ram_table_t;

typedef struct z63_host_ops {
    z63_status_t (*log_write)(uint32_t level, const char *tag, const char *msg);
    void *(*alloc_rw)(size_t size, size_t align);
    void  (*free_rw)(void *ptr);
    void  (*cache_sync_exec)(void *addr, size_t size);
    int32_t (*file_open)(const char *rel_path, uint32_t mode);
    int32_t (*file_read)(int32_t fd, void *buf, size_t len);
    int32_t (*file_write)(int32_t fd, const void *buf, size_t len);
    z63_status_t (*file_close)(int32_t fd);
    void (*sleep_ms)(uint32_t ms);
    uint64_t (*uptime_ms)(void);
    z63_status_t (*ram_table_write)(uint32_t table_id, uint32_t offset, const void *expected_orig,
                                    const void *new_data, size_t len);
    int64_t (*file_seek)(int32_t fd, int64_t offset, uint32_t whence);
    int32_t (*dir_open)(const char *rel_path);
    z63_status_t (*dir_read)(int32_t dir_fd, z63_dir_entry_t *out_entry);
    z63_status_t (*dir_close)(int32_t dir_fd);
    z63_status_t (*menu_register_item)(const z63_menu_item_t *item);
    z63_status_t (*menu_poll_event)(z63_input_event_t *out_ev);
    z63_status_t (*overlay_get_fb)(z63_fb_info_t *out_fb);
    z63_status_t (*overlay_commit)(void);
    z63_status_t (*sensor_get_orientation_deg)(int32_t *out_deg);
    z63_status_t (*sensor_get_horizon)(int32_t *out_roll_mdeg, int32_t *out_pitch_mdeg);
    z63_status_t (*sensor_get_rec_state)(uint32_t *out_state, char *out_clip_rel_path, size_t path_cap);
    int32_t (*media_pread)(const char *dcim_rel_path, uint64_t offset, void *buf, size_t len);
    z63_status_t (*media_pwrite_cas)(const char *dcim_rel_path, uint64_t offset,
                                     const void *expected_orig, const void *new_data, size_t len);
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
    /* Optional v1 tail: OVERLAY, read-only bounded live-view snapshot. */
    z63_status_t (*liveview_read_luma)(uint8_t *, uint32_t, uint32_t, uint32_t *, uint32_t *);
    /* UI_MENU: serialized, bounded periodic work. NULL callback cancels ctx
     * synchronously; images must cancel before unload. Registration is copied. */
    z63_status_t (*task_poll_register)(void (*callback)(void *), void *ctx, uint32_t interval_ms);
} z63_host_ops_t;

#define Z63_BLE_SESSIONS 8u
#define Z63_BLE_QUEUE 4u
/* Backend stop/unobserve must synchronously quiesce all borrowed buffers and
 * report delivery before OK. Failure pins the session; host must defer unload.
 * set copies requests; observe only attaches to an existing stock report path.
 * No hardware backend is installed by default. */
typedef struct z63_ble_backend {
    void *ctx;
    z63_status_t (*adv_set)(void *, const z63_ble_adv_req_t *);
    z63_status_t (*adv_stop)(void *);
    z63_status_t (*observe)(void *);
    z63_status_t (*unobserve)(void *);
} z63_ble_backend_t;
typedef struct z63_ble_session {
    struct z63_runtime *runtime;
    uint64_t caps;
    uint32_t live, handle, queued, sequence, dropped;
    z63_ble_scan_filter_t filter;
    z63_ble_report_t reports[Z63_BLE_QUEUE];
} z63_ble_session_t;

typedef struct z63_runtime {
    const uint8_t *fw_sha256;        /* 32 bytes, firmware digest */
    uint64_t available_caps;         /* caps the host port can actually service */
    z63_host_ops_t host;
    z63_ram_table_t *tables;         /* allowlist, caller-owned */
    size_t table_count;
    uint64_t active_caps;            /* caps of the module currently being served */
    z63_ble_ops_t ble_ops; /* Built in caller RW storage: no PIE pointer table. */
    z63_ble_backend_t ble_backend;
    z63_ble_session_t ble_sessions[Z63_BLE_SESSIONS];
    z63_ble_session_t *ble_adv_owner;
    uint32_t ble_generation;
} z63_runtime_t;

/* Host lifecycle: unload BEFORE releasing code/session storage; retry on error.
 * Runtime storage must outlive all APIs. Session slots are never reused within
 * a runtime lifetime, so stale API tokens cannot acquire a later instance. */
z63_status_t z63_runtime_unload_api(z63_api_t *api);
void z63_runtime_ble_dispatch(z63_runtime_t *, const z63_ble_report_t *);
z63_status_t z63_runtime_ble_bind(z63_runtime_t *, uint64_t, z63_api_t *);


void z63_runtime_init(z63_runtime_t *rt, const uint8_t *fw_sha256, uint64_t available_caps,
                      const z63_host_ops_t *host, z63_ram_table_t *tables, size_t table_count);

/* Build the api table for a module requiring `required_caps`. Fails with Z63_ERR_DENIED if any
 * required bit is unknown or unavailable. Only granted capability slots are populated. Also
 * records granted caps in rt->active_caps (used by z63_runtime_ram_table_write). */
z63_status_t z63_runtime_build_api(z63_runtime_t *rt, uint64_t required_caps, z63_api_t *out);

/* Guarded write: cap + allowlist + writable flag + overflow-safe bounds + byte-for-byte
 * expected_orig match are ALL verified before a single byte is written. Hosts bind their
 * api->ram_table_write trampoline to this. */
z63_status_t z63_runtime_ram_table_write(z63_runtime_t *rt, uint32_t table_id, uint32_t offset,
                                         const void *expected_orig, const void *new_data, size_t len);

z63_status_t z63_runtime_ram_table_read(z63_runtime_t *rt, uint32_t table_id,
                                        uint32_t offset, void *out, size_t len);

#endif
