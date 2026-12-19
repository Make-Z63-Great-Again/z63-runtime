#ifndef Z63_PLATFORM_Z6III_C201_PORT_H
#define Z63_PLATFORM_Z6III_C201_PORT_H
/* Clean-room, XIP-safe C11 thin platform adapter skeleton for Nikon Z6 III C2.01 (EG SOLID RTOS).
 *
 * Strict invariants (SPEC-ARCHITECTURE.md §2):
 *   1. ZERO hardcoded firmware addresses and ZERO OEM firmware bytes.
 *   2. ZERO writable static/global data (.data / .bss / COMMON == 0 bytes).
 *   3. Fail-closed capability discovery: unbound native function pointers in
 *      z63_c201_bindings_t leave their corresponding ZMOD_CAP_* bit cleared (0)
 *      in out_available_caps so z63_runtime_build_api() denies modules requiring them.
 */

#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"
#include "../../runtime/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* AArch64 Cortex-A53 / EXPEED 7 cache line stride used by dc cvau / ic ivau loop. */
#define Z63_C201_CACHE_LINE_BYTES 64u

/* Declarative runtime bindings populated from a validated target profile (.local.toml).
 * Any unavailable or unverified firmware service MUST be left NULL (0). */
typedef struct z63_c201_bindings {
    /* 1. ZMOD_CAP_LOG */
    z63_status_t (*log_write)(uint32_t level, const char *tag, const char *msg);

    /* 2. ZMOD_CAP_MEM (alloc_rw + free_rw required; cache_sync_exec defaults to
     *    z63_c201_cache_sync_exec when NULL) */
    void *(*alloc_rw)(size_t size, size_t align);
    void  (*free_rw)(void *ptr);
    void  (*cache_sync_exec)(void *addr, size_t size);

    /* 3. ZMOD_CAP_CARD_FS (file_open + file_read + file_write + file_close required;
     *    file_seek / dir_open / dir_read / dir_close optional sub-ops) */
    int32_t      (*file_open)(const char *rel_path, uint32_t mode);
    int32_t      (*file_read)(int32_t fd, void *buf, size_t len);
    int32_t      (*file_write)(int32_t fd, const void *buf, size_t len);
    z63_status_t (*file_close)(int32_t fd);
    int64_t      (*file_seek)(int32_t fd, int64_t offset, uint32_t whence);
    int32_t      (*dir_open)(const char *rel_path);
    z63_status_t (*dir_read)(int32_t dir_fd, z63_dir_entry_t *out_entry);
    z63_status_t (*dir_close)(int32_t dir_fd);

    /* 4. ZMOD_CAP_TASKS (both sleep_ms and uptime_ms required) */
    void     (*sleep_ms)(uint32_t ms);
    uint64_t (*uptime_ms)(void);

    /* 5. ZMOD_CAP_RAM_TABLE */
    z63_status_t (*ram_table_write)(
        uint32_t table_id,
        uint32_t offset,
        const void *expected_orig,
        const void *new_data,
        size_t len
    );

    /* 6. ZMOD_CAP_UI_MENU (both menu_register_item and menu_poll_event required) */
    z63_status_t (*menu_register_item)(const z63_menu_item_t *item);
    z63_status_t (*menu_poll_event)(z63_input_event_t *out_ev);

    /* 7. ZMOD_CAP_OVERLAY (both overlay_get_fb and overlay_commit required) */
    z63_status_t (*overlay_get_fb)(z63_fb_info_t *out_fb);
    z63_status_t (*overlay_commit)(void);

    /* 8. ZMOD_CAP_SENSOR (orientation + horizon + rec_state all required) */
    z63_status_t (*sensor_get_orientation_deg)(int32_t *out_deg);
    z63_status_t (*sensor_get_horizon)(int32_t *out_roll_mdeg, int32_t *out_pitch_mdeg);
    z63_status_t (*sensor_get_rec_state)(uint32_t *out_state, char *out_clip_rel_path, size_t path_cap);

    /* 9. ZMOD_CAP_MEDIA_META (both media_pread and media_pwrite_cas required) */
    int32_t      (*media_pread)(const char *dcim_rel_path, uint64_t offset, void *buf, size_t len);
    z63_status_t (*media_pwrite_cas)(
        const char *dcim_rel_path,
        uint64_t offset,
        const void *expected_orig,
        const void *new_data,
        size_t len
    );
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
} z63_c201_bindings_t;

/* Synchronize D-cache and I-cache across [addr, addr + size) after loading or relocating
 * executable module code in RAM.
 * - On freestanding/target AArch64 (!__APPLE__): executes 64-byte stride
 *   `dc cvau` -> `dsb ish` -> `ic ivau` -> `dsb ish` -> `isb`.
 * - On macOS/host builds: clean no-op. */
void z63_c201_cache_sync_exec(void *addr, size_t size);

/* Populate `out_ops` and compute exact `out_available_caps` bitmask from `bindings`.
 * Fail-closed: any capability whose required function pointer(s) are NULL leaves its
 * ZMOD_CAP_* bit 0 in `*out_available_caps` and leaves its `out_ops` slots NULL. */
z63_status_t z63_c201_build_host_ops(
    const z63_c201_bindings_t *bindings,
    z63_host_ops_t *out_ops,
    uint64_t *out_available_caps
);

#ifdef __cplusplus
}
#endif

#endif /* Z63_PLATFORM_Z6III_C201_PORT_H */
