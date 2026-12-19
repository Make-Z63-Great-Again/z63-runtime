#ifndef Z63_CORE_MANIFEST_H
#define Z63_CORE_MANIFEST_H
/* 100% XIP-safe C11 parser for NikonRuntime/autoload.txt.
 * Fixed capacity, zero heap allocation, zero globals. */
#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define Z63_MANIFEST_MAX_ENTRIES 32u
#define Z63_MANIFEST_NAME_MAX    64u

typedef struct z63_manifest {
    char   entries[Z63_MANIFEST_MAX_ENTRIES][Z63_MANIFEST_NAME_MAX];
    size_t count;
    size_t skipped_invalid_lines;
    size_t duplicate_count;
} z63_manifest_t;

/* Parse NikonRuntime/autoload.txt content of `len` bytes into `out_manifest`.
 * - Trims leading/trailing spaces and tabs, handles LF and CRLF;
 * - Ignores '#' comment lines and blank lines;
 * - Validates each entry with z63_sandbox_validate_rel_path() and requires
 *   a case-sensitive ".zmod" suffix with a non-empty, non-dot stem;
 * - Deduplicates identical entries;
 * - Counts invalid or over-capacity lines in out_manifest->skipped_invalid_lines.
 * Returns Z63_OK on success, Z63_ERR_INVALID on bad arguments. */
z63_status_t z63_manifest_parse(const char *text, size_t len, z63_manifest_t *out_manifest);

#ifdef __cplusplus
}
#endif

#endif /* Z63_CORE_MANIFEST_H */
