#ifndef Z63_CORE_BOOT_GUARD_H
#define Z63_CORE_BOOT_GUARD_H
/* Read-only activation state machine. All card access goes through an injected fs interface;
 * no POSIX/OS calls. State lives in a caller-provided z63_boot_guard_t. */
#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

#define Z63_REL_PATH_GATE  "modules/hello.zmod"
#define Z63_PATH_GATE      "NikonRuntime/" Z63_REL_PATH_GATE
#define Z63_PATH_DISABLE   "NikonRuntime/DISABLE"
#define Z63_PATH_WHITELIST "NikonRuntime/ENABLED.TXT"

#define Z63_MODULE_ID_MAX 32u  /* characters, excluding NUL */

typedef struct z63_fs_ops {
    void *ctx;
    /* Return 1 if file exists, 0 if not, negative z63_status_t on error. */
    int (*exists)(void *ctx, const char *path);
    /* Read up to cap bytes; store count in *out_len. Return Z63_OK or error. */
    z63_status_t (*read)(void *ctx, const char *path, void *buf, size_t cap, size_t *out_len);
    /* Create/overwrite a file. */
    z63_status_t (*write)(void *ctx, const char *path, const void *data, size_t len);
    /* Delete a file (absent file is not an error). */
    z63_status_t (*remove)(void *ctx, const char *path);
} z63_fs_ops_t;

typedef enum z63_boot_result {
    Z63_BOOT_SILENT = 0,                 /* no card / no hello.zmod: stock behaviour */
    Z63_BOOT_ACTIVE = 2,                 /* activation gate present */
    Z63_BOOT_ERROR_SILENT = 3,           /* fs error / bad args: fail closed, load nothing */
    Z63_BOOT_DISABLED = 4               /* DISABLE present: bypass */
} z63_boot_result_t;

typedef struct z63_boot_guard {
    const z63_fs_ops_t *fs;
    z63_boot_result_t state;
} z63_boot_guard_t;

typedef struct z63_module_id {
    char id[Z63_MODULE_ID_MAX + 1u];
} z63_module_id_t;

/* Check DISABLE and the gate module in that order. fs may be NULL. */
z63_boot_result_t z63_boot_guard_begin(z63_boot_guard_t *g, const z63_fs_ops_t *fs);


/* Parse whitelist text. One module ID per line; '#' starts a comment; surrounding
 * whitespace trimmed. Valid ID: 1..32 chars of [A-Za-z0-9_-.], not starting with '.',
 * no "..". Invalid lines are rejected (counted, never returned). *out_count <= max. */
z63_status_t z63_whitelist_parse(const char *text, size_t len,
                                 z63_module_id_t *out, size_t max,
                                 size_t *out_count, size_t *out_rejected);

/* Read ENABLED.TXT via fs and parse. Only allowed in ACTIVE state (else Z63_ERR_DENIED). */
z63_status_t z63_boot_guard_load_whitelist(const z63_boot_guard_t *g,
                                           char *scratch, size_t scratch_cap,
                                           z63_module_id_t *out, size_t max,
                                           size_t *out_count, size_t *out_rejected);

#endif
