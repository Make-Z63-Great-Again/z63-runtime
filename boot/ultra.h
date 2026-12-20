#ifndef Z63_ULTRA_ABI_H
#define Z63_ULTRA_ABI_H
#include <stddef.h>
#include <stdint.h>

/* Read-only prefixes of Z63-Ultra-Loader v0.1.0 FxCardPayloadBoot and IO.
 * The rest of the 144-byte argument stays owned by the calling worker. */
typedef struct {
    void *context;
    uint32_t (*mount_state)(void *);
} ultra_io_t;

typedef struct {
    uint32_t abi, bytes;
    const ultra_io_t *io;
    const char *target;
    const uint8_t *application;
    uint32_t image_bytes, capacity;
    uintptr_t copy;
    uint32_t loader_abi, loader_flags;
    uint64_t arena_address, control_address, alias_address;
    uint32_t boot_drive, payload_flags;
} ultra_boot_t;

_Static_assert(offsetof(ultra_boot_t, loader_abi) == 48, "ABI 3 loader");
_Static_assert(offsetof(ultra_boot_t, boot_drive) == 80, "ABI 3 drive");

#define ULTRA_CONTROL 0x401ff000ULL

static inline int ultra_valid(const ultra_boot_t *b)
{
    return b && b->abi == 1 && b->bytes >= 144 && b->loader_abi == 3 &&
           b->io && b->io->mount_state && b->target && b->application &&
           b->control_address == ULTRA_CONTROL && b->arena_address == 0x401a0000 &&
           (b->payload_flags & 1) && (b->boot_drive == 'A' || b->boot_drive == 'B');
}
#endif
