#ifndef Z63_CORE_CARD_SANDBOX_H
#define Z63_CORE_CARD_SANDBOX_H
/* Fail-closed card path sandbox validator (100% XIP-safe, freestanding C11).
 * Enforces strict relative path rules inside NikonRuntime/ and DCIM/<subdir>/<file>.(MP4|MOV|NEV). */
#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define Z63_SANDBOX_PATH_MAX 128u

/* Validate a relative path inside NikonRuntime/.
 * Rejects NULL, empty, length >= 128, leading or trailing '/', any '\\',
 * any control character (< 0x20 or >= 0x7F), any '.' or '..' segment,
 * or consecutive '//'.
 * Returns Z63_OK on valid path, Z63_ERR_INVALID on any violation. */
z63_status_t z63_sandbox_validate_rel_path(const char *rel_path);

/* Validate a strict DCIM media relative path: DCIM/<subdir>/<file>.(MP4|MOV|NEV).
 * Extension check is case-insensitive; prefix "DCIM/" is required; rejects
 * non-video/RAW-video extensions (.JPG, .NEF, .TXT, etc.), missing <subdir>,
 * deeper nesting, hidden dot-files, and any path traversal.
 * Returns Z63_OK on valid DCIM media path, Z63_ERR_INVALID on any violation. */
z63_status_t z63_sandbox_validate_dcim_media_path(const char *rel_path);

#ifdef __cplusplus
}
#endif

#endif /* Z63_CORE_CARD_SANDBOX_H */
