#include "z6iii_c201_port.h"

static void z63_c201_zero_host_ops(z63_host_ops_t *ops)
{
    ops->nor_read = NULL;
    ops->liveview_read_luma = NULL;
    ops->task_poll_register = NULL;
    ops->nand_read = NULL;
    ops->menu_defer = NULL;
    ops->language_refresh = NULL;
    ops->snor_rec8_info = NULL;
    ops->snor_rec8_read = NULL;
    ops->snor_rec8_persist_flag = NULL;
    ops->log_write = NULL;
    ops->alloc_rw = NULL;
    ops->free_rw = NULL;
    ops->cache_sync_exec = NULL;
    ops->file_open = NULL;
    ops->file_read = NULL;
    ops->file_write = NULL;
    ops->file_close = NULL;
    ops->sleep_ms = NULL;
    ops->uptime_ms = NULL;
    ops->ram_table_write = NULL;
    ops->ram_table_read = NULL;
    ops->file_seek = NULL;
    ops->dir_open = NULL;
    ops->dir_read = NULL;
    ops->dir_close = NULL;
    ops->menu_register_item = NULL;
    ops->menu_poll_event = NULL;
    ops->overlay_get_fb = NULL;
    ops->overlay_commit = NULL;
    ops->sensor_get_orientation_deg = NULL;
    ops->sensor_get_horizon = NULL;
    ops->sensor_get_rec_state = NULL;
    ops->media_pread = NULL;
    ops->media_pwrite_cas = NULL;
}

void z63_c201_cache_sync_exec(void *addr, size_t size)
{
    if (addr == NULL || size == 0u) {
        return;
    }

#if defined(__aarch64__) && !defined(__APPLE__)
    {
        const uintptr_t line_mask = (uintptr_t)Z63_C201_CACHE_LINE_BYTES - 1u;
        const uintptr_t raw_start = (uintptr_t)addr;
        const uintptr_t start = raw_start & ~line_mask;
        uintptr_t end = raw_start + (uintptr_t)size;
        uintptr_t line;

        if (end < raw_start) {
            end = ~(uintptr_t)0;
        }

        for (line = start; line < end; line += (uintptr_t)Z63_C201_CACHE_LINE_BYTES) {
            __asm__ __volatile__("dc cvau, %0" : : "r"(line) : "memory");
            if (end - line <= (uintptr_t)Z63_C201_CACHE_LINE_BYTES) {
                break;
            }
        }
        __asm__ __volatile__("dsb ish" : : : "memory");

        /* Callers patch firmware instructions via the RW-NX RAM alias (exec + DELTA);
         * Cortex-A53 VIPT I-cache requires invalidating the executed VA globally. */
        __asm__ __volatile__("ic ialluis" : : : "memory");
        __asm__ __volatile__("dsb ish" : : : "memory");
        __asm__ __volatile__("isb" : : : "memory");
    }
#else
    (void)addr;
    (void)size;
#endif
}

z63_status_t z63_c201_build_host_ops(
    const z63_c201_bindings_t *bindings,
    z63_host_ops_t *out_ops,
    uint64_t *out_available_caps)
{
    uint64_t caps = 0ULL;

    if (out_ops != NULL) {
        z63_c201_zero_host_ops(out_ops);
    }
    if (out_available_caps != NULL) {
        *out_available_caps = 0ULL;
    }
    if (bindings == NULL || out_ops == NULL || out_available_caps == NULL) {
        return Z63_ERR_INVALID;
    }

    /* 1. ZMOD_CAP_LOG */
    if (bindings->log_write != NULL) {
        out_ops->log_write = bindings->log_write;
        caps |= ZMOD_CAP_LOG;
    }

    /* 2. ZMOD_CAP_MEM: requires both alloc_rw and free_rw; cache_sync_exec defaults
     *    to the AArch64 hardware cache maintenance primitive when not overridden. */
    if (bindings->alloc_rw != NULL && bindings->free_rw != NULL) {
        out_ops->alloc_rw = bindings->alloc_rw;
        out_ops->free_rw = bindings->free_rw;
        out_ops->cache_sync_exec = (bindings->cache_sync_exec != NULL)
            ? bindings->cache_sync_exec
            : z63_c201_cache_sync_exec;
        caps |= ZMOD_CAP_MEM;
    }

    /* 3. ZMOD_CAP_CARD_FS: requires core open/read/write/close quad. Optional seek/dir
     *    callbacks are bound only when core card I/O is present. */
    if (bindings->file_open != NULL &&
        bindings->file_read != NULL &&
        bindings->file_write != NULL &&
        bindings->file_close != NULL) {
        out_ops->file_open = bindings->file_open;
        out_ops->file_read = bindings->file_read;
        out_ops->file_write = bindings->file_write;
        out_ops->file_close = bindings->file_close;
        out_ops->file_seek = bindings->file_seek;
        out_ops->dir_open = bindings->dir_open;
        out_ops->dir_read = bindings->dir_read;
        out_ops->dir_close = bindings->dir_close;
        caps |= ZMOD_CAP_CARD_FS;
    }

    /* 4. ZMOD_CAP_TASKS: requires both sleep_ms and uptime_ms. */
    if (bindings->sleep_ms != NULL && bindings->uptime_ms != NULL) {
        out_ops->sleep_ms = bindings->sleep_ms;
        out_ops->uptime_ms = bindings->uptime_ms;
        caps |= ZMOD_CAP_TASKS;
    }

    /* 5. ZMOD_CAP_RAM_TABLE */
    if (bindings->ram_table_write != NULL) {
        out_ops->ram_table_write = bindings->ram_table_write;
        out_ops->ram_table_read = bindings->ram_table_read;
        caps |= ZMOD_CAP_RAM_TABLE;
    }

    /* 6. ZMOD_CAP_UI_MENU: requires both menu_register_item and menu_poll_event. */
    if (bindings->menu_register_item != NULL && bindings->menu_poll_event != NULL) {
        out_ops->menu_register_item = bindings->menu_register_item;
        out_ops->menu_poll_event = bindings->menu_poll_event;
        caps |= ZMOD_CAP_UI_MENU;
    }

    /* 7. ZMOD_CAP_OVERLAY: requires both overlay_get_fb and overlay_commit. */
    if (bindings->overlay_get_fb != NULL && bindings->overlay_commit != NULL) {
        out_ops->overlay_get_fb = bindings->overlay_get_fb;
        out_ops->overlay_commit = bindings->overlay_commit;
        caps |= ZMOD_CAP_OVERLAY;
    }

    /* 8. ZMOD_CAP_SENSOR: requires orientation + horizon + rec_state. */
    if (bindings->sensor_get_orientation_deg != NULL &&
        bindings->sensor_get_horizon != NULL &&
        bindings->sensor_get_rec_state != NULL) {
        out_ops->sensor_get_orientation_deg = bindings->sensor_get_orientation_deg;
        out_ops->sensor_get_horizon = bindings->sensor_get_horizon;
        out_ops->sensor_get_rec_state = bindings->sensor_get_rec_state;
        caps |= ZMOD_CAP_SENSOR;
    }

    /* 9. ZMOD_CAP_MEDIA_META: requires both media_pread and media_pwrite_cas. */
    if (bindings->media_pread != NULL && bindings->media_pwrite_cas != NULL) {
        out_ops->media_pread = bindings->media_pread;
        out_ops->media_pwrite_cas = bindings->media_pwrite_cas;
        caps |= ZMOD_CAP_MEDIA_META;
    }

    if ((caps & (ZMOD_CAP_RAM_TABLE | ZMOD_CAP_UI_MENU)) ==
        (ZMOD_CAP_RAM_TABLE | ZMOD_CAP_UI_MENU)) out_ops->language_refresh = bindings->language_refresh;
    if (caps & ZMOD_CAP_RAM_TABLE) {
        out_ops->snor_rec8_info = bindings->snor_rec8_info;
        out_ops->snor_rec8_read = bindings->snor_rec8_read;
        if (caps & ZMOD_CAP_CARD_FS) out_ops->snor_rec8_persist_flag = bindings->snor_rec8_persist_flag;
    }
    if ((caps & (ZMOD_CAP_CARD_FS | ZMOD_CAP_OVERLAY)) ==
        (ZMOD_CAP_CARD_FS | ZMOD_CAP_OVERLAY)) {
        out_ops->nor_read = bindings->nor_read;
        out_ops->nand_read = bindings->nand_read;
        if (caps & ZMOD_CAP_UI_MENU) out_ops->menu_defer = bindings->menu_defer;
    }
    if (caps & ZMOD_CAP_OVERLAY) {
        out_ops->liveview_read_luma = bindings->liveview_read_luma;
    }
    if (caps & ZMOD_CAP_UI_MENU) out_ops->task_poll_register = bindings->task_poll_register;
    *out_available_caps = caps;
    return Z63_OK;
}
