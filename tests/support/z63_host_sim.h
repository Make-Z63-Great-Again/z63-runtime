#ifndef Z63_SIM_HOST_SIM_H
#define Z63_SIM_HOST_SIM_H

/* macOS / POSIX Desktop Host Simulator for Z6III-runtime.
 *
 * Provides a full z63_host_ops_t implementation backed by a local directory acting as a
 * virtual CFexpress card (<card_root>/NikonRuntime/ and <card_root>/DCIM/), strict path traversal
 * sandboxing, guarded in-place DCIM media compare-and-swap (MP4/MOV/NEV), RGBA8888 overlay
 * framebuffer with binary P6 .ppm screenshot export, menu & key queue, and virtual sensors.
 */

#include <stddef.h>
#include <stdint.h>

#include "runtime.h"
#include "ui_fb.h"
#include "zmod_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define Z63_SIM_DEFAULT_FB_W    640u
#define Z63_SIM_DEFAULT_FB_H    360u
#define Z63_SIM_MAX_MENU_ITEMS  32u
#define Z63_SIM_MAX_EVENTS      64u
#define Z63_SIM_MAX_TABLES      16u
#define Z63_SIM_MAX_FDS         16u
#define Z63_SIM_MAX_DIRS        8u

#define Z63_SIM_ALL_CAPS ( \
    ZMOD_CAP_LOG        | \
    ZMOD_CAP_MEM        | \
    ZMOD_CAP_CARD_FS    | \
    ZMOD_CAP_TASKS      | \
    ZMOD_CAP_UI_MENU    | \
    ZMOD_CAP_OVERLAY    | \
    ZMOD_CAP_RAM_TABLE  | \
    ZMOD_CAP_SENSOR     | \
    ZMOD_CAP_MEDIA_META   \
)

typedef struct z63_sim_file_slot {
    int used;
    void *fp;
    uint32_t mode;
} z63_sim_file_slot_t;

typedef struct z63_sim_dir_slot {
    int used;
    void *dirp;
    char dir_full_path[1024];
} z63_sim_dir_slot_t;

typedef struct z63_host_sim {
    char card_root[768];
    uint8_t fw_sha256[32];

    z63_host_ops_t ops;
    z63_runtime_t rt;

    z63_ram_table_t tables[Z63_SIM_MAX_TABLES];
    size_t table_count;

    z63_fb_info_t fb;
    uint32_t commit_count;
    const uint8_t *live_luma;
    uint32_t live_w, live_h, clear_count;
    void (*periodic)(void *);
    void *periodic_ctx;
    uint32_t periodic_ms;


    z63_menu_item_t menu_items[Z63_SIM_MAX_MENU_ITEMS];
    size_t menu_item_count;
    size_t menu_selected_idx;

    z63_input_event_t event_queue[Z63_SIM_MAX_EVENTS];
    size_t event_head;
    size_t event_tail;
    size_t event_count;

    int32_t orientation_deg;
    int32_t roll_mdeg;
    int32_t pitch_mdeg;
    uint32_t rec_state;
    char rec_clip_rel_path[256];

    uint64_t sim_uptime_ms;
    uint32_t log_count;

    z63_sim_file_slot_t files[Z63_SIM_MAX_FDS];
    z63_sim_dir_slot_t dirs[Z63_SIM_MAX_DIRS];
} z63_host_sim_t;

/* Initialize simulator backed by card_root (creates <card_root>/Z63RT and <card_root>/DCIM).
 * If fb_width == 0 or fb_height == 0, defaults to 640x360 RGBA8888.
 * If fw_sha256 == NULL, uses 32 bytes of 0x11. Automatically activates `sim`. */
z63_status_t z63_sim_init(
    z63_host_sim_t *sim,
    const char *card_root,
    uint32_t fb_width,
    uint32_t fb_height,
    const uint8_t *fw_sha256
);

/* Close any open handles and free the overlay framebuffer. */
void z63_sim_destroy(z63_host_sim_t *sim);

/* Bind `sim` as the active simulator instance for z63_host_ops_t ABI trampolines. */
void z63_sim_activate(z63_host_sim_t *sim);

/* Register a virtual RAM table in the simulator allowlist. */
z63_status_t z63_sim_register_ram_table(
    z63_host_sim_t *sim,
    uint32_t table_id,
    uint8_t *base,
    uint32_t size,
    uint32_t flags
);

/* Enqueue a synthetic key event into the runtime extension menu input queue. */
z63_status_t z63_sim_push_key(
    z63_host_sim_t *sim,
    uint32_t key,
    uint32_t pressed,
    uint64_t timestamp_ms
);

/* Virtual sensor & recording state setters for testing modules. */
void z63_sim_set_orientation(z63_host_sim_t *sim, int32_t orientation_deg);
void z63_sim_set_horizon(z63_host_sim_t *sim, int32_t roll_mdeg, int32_t pitch_mdeg);
void z63_sim_set_rec_state(z63_host_sim_t *sim, uint32_t state, const char *clip_rel_path);

/* Render the current registered menu items onto the simulator overlay framebuffer. */
z63_status_t z63_sim_render_menu(z63_host_sim_t *sim, const char *title);

/* Export the RGBA8888 overlay framebuffer to a binary P6 .ppm image file. */
z63_status_t z63_sim_export_ppm(const z63_host_sim_t *sim, const char *ppm_path);

#ifdef __cplusplus
}
#endif

#endif /* Z63_SIM_HOST_SIM_H */
