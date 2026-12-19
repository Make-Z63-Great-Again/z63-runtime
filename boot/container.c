#include "z63rt_port.h"
#include "z63rt_loader_abi.h"
#include "z63rt_platform_abi.h"
#include "sha256.h"
#include "z63_mem.h"

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int z63rt_text_contains(uintptr_t base, size_t size, uintptr_t entry)
{
    return size >= 4 && size <= UINTPTR_MAX - base &&
           (entry & 3u) == 0 && entry >= base && entry - base <= size - 4;
}

/* V1 text contains instructions only. Check PC-relative control transfers. */
static int branches_in_text(const uint8_t *text, uint32_t size)
{
    for (uint32_t pc = 0; pc < size; pc += 4) {
        uint32_t insn = le32(text + pc);
        uint32_t field;
        unsigned bits;

        if ((insn & 0x7c000000u) == 0x14000000u) { /* B, BL */
            bits = 26;
            field = insn;
        } else if ((insn & 0xff000000u) == 0x54000000u ||
                   (insn & 0x7e000000u) == 0x34000000u) { /* B.cond, CBZ/CBNZ */
            bits = 19;
            field = insn >> 5;
        } else if ((insn & 0x7e000000u) == 0x36000000u) { /* TBZ/TBNZ */
            bits = 14;
            field = insn >> 5;
        } else {
            continue;
        }
        uint32_t sign = 1u << (bits - 1u);
        int32_t displacement = (int32_t)(field & (sign - 1u)) - (int32_t)(field & sign);
        int64_t target = (int64_t)pc + (int64_t)displacement * 4;
        if (target < 0 || target > size - 4u)
            return 0;
    }
    return 1;
}

int z63rt_validate_image(const uint8_t *file, size_t len, z63rt_image_kind_t kind,
                         const z63rt_identity_t *identity, z63rt_image_t *out)
{
    const uint8_t zero[64] = {0};
    const int port = kind == Z63RT_PORT_IMAGE;
    const size_t payload = Z63RT_PAYLOAD_OFFSET;
    uint8_t digest[32];
    z63rt_image_t image;

    if (!file || !out || (kind != Z63RT_BOOT_IMAGE && !port) ||
        len <= payload || len > Z63RT_CONTAINER_LIMIT ||
        memcmp(file, port ? "Z63PORT\0" : "Z63BOOT\0", 8) != 0 ||
        file[8] != Z63RT_FORMAT || file[9] != 0 ||
        file[10] != (port ? Z63RT_PLATFORM_ABI : Z63RT_LOADER_ABI) || file[11] != 0 ||
        file[12] != Z63RT_ARCH_AARCH64 || file[13] != 0 ||
        file[14] != 2 || file[15] != 0 || le32(file + 16) != len)
        return 0;
    if (port ? (!identity || memcmp(file + 20, identity->model, 16) != 0 ||
                memcmp(file + 36, identity->firmware, 16) != 0 ||
                memcmp(file + 52, identity->digest, 32) != 0 ||
                file[20] == 0 || file[36] == 0 || memcmp(file + 52, zero, 32) == 0)
             : memcmp(file + 20, zero, sizeof(zero)) != 0)
        return 0;

    /* Entry precedes the segment table. Digest covers both. */
    image.entry = le32(file + Z63RT_HEADER_SIZE);
    image.text = (z63rt_segment_t){le32(file + 120), le32(file + 124), 5};
    image.rodata = (z63rt_segment_t){le32(file + 128), le32(file + 132), 4};
    if (le32(file + 136) != 0 || image.text.offset || image.text.size < 4 ||
        image.text.size > len - payload || (image.text.size & 3u) != 0 ||
        image.rodata.offset != ((image.text.size + Z63RT_PAGE - 1u) & ~(Z63RT_PAGE - 1u)) ||
        image.rodata.offset >= len - payload ||
        image.rodata.size != len - payload - image.rodata.offset ||
        !z63rt_text_contains(0, image.text.size, image.entry))
        return 0;
    for (size_t i = image.text.size; i < image.rodata.offset; ++i)
        if (file[payload + i] != 0)
            return 0;
    z63_sha256(file + Z63RT_HEADER_SIZE, len - Z63RT_HEADER_SIZE, digest);
    if (memcmp(digest, file + 84, sizeof(digest)) != 0 ||
        !branches_in_text(file + payload, image.text.size))
        return 0;
    *out = image;
    return 1;
}

uintptr_t z63rt_map_checked(const z63rt_loader_t *loader, z63rt_image_kind_t kind,
                           const uint8_t *file, const z63rt_image_t *image)
{
    uintptr_t base = loader->map_image(loader->ctx, kind, file + Z63RT_PAYLOAD_OFFSET, image);
    if (!base || base % Z63RT_PAGE ||
        image->rodata.offset + image->rodata.size > UINTPTR_MAX - base ||
        loader->check_mapping(loader->ctx, base, image->text.size, 5) != 1 ||
        loader->check_mapping(loader->ctx, base + image->rodata.offset, image->rodata.size, 4) != 1 ||
        !z63rt_text_contains(base, image->text.size, base + image->entry))
        return 0;
    return base + image->entry;
}
