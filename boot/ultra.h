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
/* C2.01 stock EG, legacy body and complete component respectively. */
static const uint8_t ultra_body[32] = {
    0x23, 0x6b, 0xbd, 0x87, 0x4e, 0x09, 0x42, 0xfd,
    0x91, 0xfb, 0x54, 0xa9, 0x9a, 0xf4, 0x56, 0xf4,
    0xeb, 0xcc, 0x0f, 0xd9, 0x66, 0xaf, 0x93, 0x07,
    0x53, 0xc4, 0x3e, 0xfd, 0x18, 0x39, 0xfe, 0x87,
};
static const uint8_t ultra_full[32] = {
    0xd7, 0x8e, 0x4d, 0x03, 0x58, 0xf5, 0x50, 0xd9,
    0xf3, 0xa3, 0xa9, 0xda, 0x3a, 0x8b, 0xee, 0xe3,
    0x14, 0xa3, 0xb9, 0x0d, 0xe8, 0xbc, 0xc1, 0x31,
    0x17, 0xe0, 0x29, 0xf7, 0x82, 0x1c, 0xf2, 0x52,
};

static inline int ultra_identity_valid(const ultra_boot_t *b)
{
    if (!b || !b->target || !b->application) return 0;
    int legacy = b->application[0] == ultra_body[0];
    const char *id = legacy ? "P_236BBD" : "P_D78E4D";
    const uint8_t *digest = legacy ? ultra_body : ultra_full;
    for (unsigned i = 0; i < 9; ++i)
        if (b->target[i] != id[i]) return 0;
    for (unsigned i = 0; i < 32; ++i)
        if (b->application[i] != digest[i]) return 0;
    return 1;
}
#endif
