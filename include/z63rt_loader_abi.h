#ifndef Z63RT_LOADER_ABI_H
#define Z63RT_LOADER_ABI_H

#include "z63rt_port.h"
#include "zmod_abi.h"

#define Z63RT_LOADER_ABI 1u
#define Z63RT_ROOT "NikonRuntime/"
#define Z63RT_DISABLE Z63RT_ROOT "DISABLE"
#define Z63RT_ACTIVATE Z63RT_ROOT "modules/hello.zmod"

typedef struct z63rt_loader z63rt_loader_t;
typedef struct z63rt_session z63rt_session_t;

typedef z63_status_t (*z63rt_runtime_entry)(const z63rt_loader_t *, z63rt_session_t *);

struct z63rt_session {
    int boot_in_progress;
    uint32_t modules_loaded;
    uint32_t modules_failed;
};

struct z63rt_loader {
    uint32_t abi;
    uint32_t size;
    void *ctx;
    /* Called in serialized stock task context. Establishes initialization,
     * live canonical identity and mandatory stock instruction fingerprints. */
    int (*measure_ready)(void *, z63rt_identity_t *);
    int (*exists)(void *, const char *);
    /* Reads one complete snapshot, failing on truncation or oversize. */
    z63_status_t (*read)(void *, const char *, void *, size_t, size_t *);
    /* Copies into isolated RW/NX memory, seals text RX and rodata R/NX,
     * cleans D-cache, invalidates I-cache, and leaves the mapping pinned.
     * Returns the page-aligned image base, or zero on failure. */
    uintptr_t (*map_image)(void *, z63rt_image_kind_t, const uint8_t *,
                           const z63rt_image_t *);
    /* Checks the live mapping over the full byte range, including RO/NX. */
    int (*check_mapping)(void *, uintptr_t, size_t, uint32_t);
    /* Verifies the live Loader text bytes and RX mapping against the
     * installation manifest, following stock copy/remap. */
    int (*check_loader)(void *);
    /* Optional services for the minimal C2.00 Port. Protect rounds to full
     * pages and returns success after all necessary TLB synchronization. */
    z63_status_t (*protect)(void *, uintptr_t, size_t, uint32_t);
    z63_status_t (*log_write)(uint32_t, const char *, const char *);
    size_t module_stack_available;
    uint8_t *file;
    size_t file_cap;
    uint8_t *module_image;
    size_t module_cap;
    /* Trusted immutable target selection from firmware-side configuration. */
    const char *port_path;
    const z63rt_identity_t *expected_identity;
    z63rt_identity_t identity;
    /* Consecutive module slots of module_cap bytes. Zero selects one slot. */
    size_t module_slots;
    /* Optional suitably aligned, disjoint, session-lifetime writable storage. */
    void *module_state;
    size_t module_state_capacity;
    /* Optional packed page pool. Zero preserves fixed-size slots. */
    size_t module_pool_size;
};

z63_status_t z63rt_runtime_start(const z63rt_loader_t *, z63rt_session_t *);
uintptr_t z63rt_map_checked(const z63rt_loader_t *, z63rt_image_kind_t,
                           const uint8_t *, const z63rt_image_t *);

#endif
