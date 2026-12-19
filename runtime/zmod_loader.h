#ifndef Z63_CORE_ZMOD_LOADER_H
#define Z63_CORE_ZMOD_LOADER_H
/* In-camera .zmod v1 validator + loader. Mirrors plugins/tools/zmod_pack.py validate_zmod().
 * Fail-closed: any violation returns a non-zero z63_zmod_err_t and nothing is loaded. */
#include <stddef.h>
#include <stdint.h>

#include "zmod_abi.h"

typedef enum z63_zmod_err {
    Z63_ZMOD_OK = 0,
    Z63_ZMOD_E_ARG,
    Z63_ZMOD_E_TOO_SHORT,
    Z63_ZMOD_E_TOO_LARGE,
    Z63_ZMOD_E_MAGIC,
    Z63_ZMOD_E_FORMAT_VERSION,
    Z63_ZMOD_E_HEADER_SIZE,
    Z63_ZMOD_E_ABI,
    Z63_ZMOD_E_ISA,
    Z63_ZMOD_E_KIND,
    Z63_ZMOD_E_SEG_COUNT,
    Z63_ZMOD_E_RELOC_COUNT,
    Z63_ZMOD_E_RESERVED,
    Z63_ZMOD_E_TOTAL_SIZE,
    Z63_ZMOD_E_IMAGE_SIZE,
    Z63_ZMOD_E_IMAGE_ALIGN,
    Z63_ZMOD_E_STACK_BOUNDS,
    Z63_ZMOD_E_STACK_ALIGN,
    Z63_ZMOD_E_FW_MISMATCH,
    Z63_ZMOD_E_BODY_SHA,
    Z63_ZMOD_E_TABLES_TRUNC,
    Z63_ZMOD_E_SEG_FLAGS,
    Z63_ZMOD_E_SEG_NOT_READABLE,
    Z63_ZMOD_E_SEG_WX,
    Z63_ZMOD_E_SEG_ALIGN,
    Z63_ZMOD_E_SEG_MEM_ALIGN,
    Z63_ZMOD_E_SEG_SIZES,
    Z63_ZMOD_E_SEG_IMAGE_BOUNDS,
    Z63_ZMOD_E_SEG_MEM_OVERLAP,
    Z63_ZMOD_E_SEG_PAGE_PERM,
    Z63_ZMOD_E_SEG_FILE_BOUNDS,
    Z63_ZMOD_E_SEG_FILE_OVERLAP,
    Z63_ZMOD_E_ENTRY_ALIGN,
    Z63_ZMOD_E_ENTRY_RANGE,
    Z63_ZMOD_E_RELOC_TYPE,
    Z63_ZMOD_E_RELOC_ALIGN,
    Z63_ZMOD_E_RELOC_DUP,
    Z63_ZMOD_E_RELOC_DEST,
    Z63_ZMOD_E_RELOC_TARGET,
    Z63_ZMOD_E_IMAGE_BUF
} z63_zmod_err_t;

typedef struct z63_zmod_segment {
    uint32_t offset;
    uint32_t size;
    uint32_t flags; /* ZMOD_SEG_* */
} z63_zmod_segment_t;

typedef struct z63_zmod_info {
    uint16_t abi_version;
    uint16_t kind;
    uint16_t segment_count;
    uint32_t reloc_count;
    uint32_t total_file_size;
    uint32_t loaded_image_size;
    uint32_t entry_offset;
    uint32_t stack_size;
    uint64_t required_caps;
    z63_zmod_segment_t segments[ZMOD_MAX_SEGMENTS];
} z63_zmod_info_t;

/* Validate only. expected_fw_sha256 (32 bytes) may be NULL to skip the binding check
 * (host tooling only; the in-camera path MUST pass the real firmware digest).
 * Rejects abi_version > ZMOD_ABI_VERSION_1 (this runtime cannot provide a newer table). */
z63_zmod_err_t z63_zmod_validate(const uint8_t *blob, size_t len,
                                 const uint8_t *expected_fw_sha256,
                                 z63_zmod_info_t *info);

/* Validate, then build the image into caller memory `image` (>= loaded_image_size bytes):
 * zero-fill, copy file-backed segments, zero BSS tails, apply R_AARCH64_RELATIVE relocs.
 * The image buffer is not touched unless full validation has already passed. Entry address is
 * image + info->entry_offset. Caller owns page permission setup + cache maintenance. */
z63_zmod_err_t z63_zmod_load(const uint8_t *blob, size_t len,
                             const uint8_t *expected_fw_sha256,
                             uint8_t *image, size_t image_cap,
                             z63_zmod_info_t *info);

const char *z63_zmod_err_name(z63_zmod_err_t err);

#endif
