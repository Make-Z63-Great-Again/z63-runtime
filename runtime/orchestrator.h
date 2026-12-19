#ifndef Z63_CORE_ORCHESTRATOR_H
#define Z63_CORE_ORCHESTRATOR_H
/* 100% XIP-safe C11 runtime boot orchestrator.
 * Coordinates boot_guard, manifest (autoload.txt), zmod_loader, and capability-gated runtime
 * using only caller-provided stack/scratch buffers and zero globals. */
#include <stddef.h>
#include <stdint.h>

#include "boot_guard.h"
#include "card_sandbox.h"
#include "manifest.h"
#include "runtime.h"
#include "zmod_abi.h"
#include "zmod_loader.h"

#ifdef __cplusplus
extern "C" {
#endif

#define Z63_PATH_AUTOLOAD         "NikonRuntime/autoload.txt"
#define Z63_REL_PATH_AUTOLOAD     "autoload.txt"

/* Sentinel return value from z63_module_exec_fn to simulate an in-module crash/power loss
 * during module execution. */
#define Z63_EXEC_SIMULATE_CRASH   (-999)

typedef z63_fs_ops_t z63_boot_ops_t;

typedef enum z63_boot_decision {
    Z63_BOOT_DECISION_SILENT    = 0, /* No card or no NikonRuntime/modules/hello.zmod: stock behaviour */
    Z63_BOOT_DECISION_DISABLED  = 1, /* NikonRuntime/DISABLE kill-switch present: abort */
    Z63_BOOT_DECISION_NORMAL    = 3, /* Execute the activation gate module */
    Z63_BOOT_DECISION_ERROR     = 4  /* Card I/O or parameter error: fail closed */
} z63_boot_decision_t;

typedef enum z63_entry_stage {
    Z63_STAGE_NONE       = 0,
    Z63_STAGE_PATH_CHECK = 1,
    Z63_STAGE_FILE_READ  = 2,
    Z63_STAGE_ZMOD_LOAD  = 3,
    Z63_STAGE_BUILD_API  = 4,
    Z63_STAGE_EXEC       = 5
} z63_entry_stage_t;

typedef struct z63_loaded_module {
    const char     *rel_path;     /* Validated relative module path in NikonRuntime/ */
    uint8_t        *image_base;   /* Loaded & relocated RAM image buffer */
    size_t          image_size;   /* info.loaded_image_size */
    uint32_t        entry_offset; /* info.entry_offset */
    const uint8_t  *entry_code;   /* Pointer to entry instruction (image_base + entry_offset) */
    z63_zmod_info_t info;         /* Validated .zmod header metadata */
    void           *user_ctx;     /* Caller context from z63_orchestrator_cfg_t.exec_user_ctx */
} z63_loaded_module_t;

typedef int (*z63_module_exec_fn)(
    const z63_api_t *api,
    const z63_mod_ctx_t *ctx,
    const z63_loaded_module_t *loaded
);

typedef struct z63_entry_result {
    char              rel_path[Z63_MANIFEST_NAME_MAX];
    z63_entry_stage_t stage;
    z63_status_t      status;
    z63_zmod_err_t    loader_err;
    int               exec_rc;
} z63_entry_result_t;

typedef struct z63_boot_report {
    z63_boot_decision_t decision;
    size_t              attempted;
    size_t              loaded_ok;
    size_t              failed;
    size_t              skipped_invalid_lines;
    int                 crash_simulated;
    z63_status_t        cleanup_error; /* Stop loading; caller must retain storage on failure. */
    size_t              resident_bytes; /* Packed pool committed only after successful entry. */
    z63_entry_result_t  entries[1u + Z63_MANIFEST_MAX_ENTRIES]; /* Gate first, then autoload attempts */
} z63_boot_report_t;

typedef struct z63_module_instance {
    z63_api_t api;
    z63_mod_ctx_t context;
    char path[Z63_MANIFEST_NAME_MAX];
    /* Longest root + data/ + 63-byte basename minus .zmod + NUL <= 77.
     * Keep resident metadata within the Loader's fixed two-page reservation. */
    char data_dir[80];
} z63_module_instance_t;

typedef struct z63_orchestrator_cfg {
    const z63_boot_ops_t *boot_ops;
    z63_runtime_t        *runtime;
    z63_module_exec_fn    exec_fn;
    void                 *exec_user_ctx;
    uint8_t              *file_buf;
    size_t                file_buf_cap;
    uint8_t              *image_buf;
    size_t                image_buf_cap;
    int                   simulate_crash;
    /* Optional resident image pool; zero retains the scratch executor. */
    size_t                image_slots;
    z63_module_instance_t *instances; /* Optional storage for image_slots instances. */
    /* Nonzero packs page-aligned images into this byte budget. image_buf_cap
     * remains the maximum individual image size; image_slots bounds instances. */
    size_t                image_pool_size;
} z63_orchestrator_cfg_t;

/* Evaluate DISABLE and activation gate presence without card writes. */
z63_boot_decision_t z63_boot_guard_enter(z63_boot_guard_t *guard, const z63_boot_ops_t *boot_ops);


/* Execute the full fail-closed boot sequence using caller-provided buffers. */
z63_status_t z63_orchestrator_run(const z63_orchestrator_cfg_t *cfg, z63_boot_report_t *out_report);

/* Load the verified gate and then the manifest; card access is read-only. */
z63_status_t z63_orchestrator_run_modules(const z63_orchestrator_cfg_t *cfg,
                                       z63_boot_report_t *report, const char *root);

#ifdef __cplusplus
}
#endif

#endif /* Z63_CORE_ORCHESTRATOR_H */
