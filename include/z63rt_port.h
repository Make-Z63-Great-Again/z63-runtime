#ifndef Z63RT_PORT_H
#define Z63RT_PORT_H

#include <stddef.h>
#include <stdint.h>

#define Z63RT_FORMAT 1u
#define Z63RT_ARCH_AARCH64 1u
#define Z63RT_HEADER_SIZE 116u
#define Z63RT_PAYLOAD_OFFSET 140u
#define Z63RT_CONTAINER_LIMIT (1024u * 1024u)
#define Z63RT_PAGE 4096u

typedef struct z63rt_identity {
    char model[16];
    char firmware[16];
    uint8_t digest[32];
} z63rt_identity_t;

typedef enum z63rt_image_kind {
    Z63RT_BOOT_IMAGE,
    Z63RT_PORT_IMAGE
} z63rt_image_kind_t;

typedef struct z63rt_segment {
    uint32_t offset;
    uint32_t size;
    uint32_t flags; /* ELF PF_R (4) or PF_R|PF_X (5) */
} z63rt_segment_t;

typedef struct z63rt_image {
    uint32_t entry;
    z63rt_segment_t text;
    z63rt_segment_t rodata;
} z63rt_image_t;

/* Runtime service ABI is append-only; Port bindings forward the optional
 * OVERLAY liveview_read_luma and UI_MENU task_poll_register
 * tail from zmod_abi.h. No firmware addresses belong in this wire format. */

/* The wire header is little-endian and never cast to a C structure. */
int z63rt_validate_image(const uint8_t *file, size_t len, z63rt_image_kind_t kind,
                         const z63rt_identity_t *identity, z63rt_image_t *out);
int z63rt_text_contains(uintptr_t base, size_t size, uintptr_t entry);

#endif
