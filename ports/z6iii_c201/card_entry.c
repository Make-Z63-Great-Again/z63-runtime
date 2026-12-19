#include "z63rt_platform_abi.h"
#include "z6iii_c201_port.h"
#include "z63_mem.h"
#include "target_profile.h"
#include "card_services.h"
/* Port-owned font adapter, defined by card_services.c. */
z63_status_t font_ext_apply(uint32_t enable);

static const z63rt_identity_t target = TARGET_IDENTITY;

static int execute_module(const z63_api_t *api, const z63_mod_ctx_t *ctx,
                          const z63_loaded_module_t *module)
{
    const z63rt_loader_t *loader = module->user_ctx;
    uintptr_t base = (uintptr_t)module->image_base;
    int result = Z63_ERR_DENIED;

    if (module->info.stack_size > loader->module_stack_available)
        return result;
    z63_c201_cache_sync_exec(module->image_base, module->image_size);
    for (unsigned i = 0; i < module->info.segment_count; ++i) {
        const z63_zmod_segment_t *segment = &module->info.segments[i];
        uint32_t flags = 4u | (segment->flags & ZMOD_SEG_W) |
                         ((segment->flags & ZMOD_SEG_X) ? 1u : 0u);

        if (loader->protect(loader->ctx, base + segment->offset, segment->size, flags) != Z63_OK ||
            loader->check_mapping(loader->ctx, base + segment->offset, segment->size, flags) != 1) {
            *(volatile uint32_t *)0xa165f0198ULL = 0x201u;
            *(volatile uint32_t *)0xa165f019cULL = flags;
            goto restore;
        }
    }
    const z63_api_t *resident_api = c201_services_begin(api, module);
    if (!resident_api) {
        *(volatile uint32_t *)0xa165f0198ULL = 0x202u;
        *(volatile uint32_t *)0xa165f019cULL = (uint32_t)base;
        goto restore;
    }
    result = c201_services_end(((zmod_entry_fn)(uintptr_t)module->entry_code)(resident_api, ctx));
    if (result == Z63_OK || result == Z63_EXEC_SIMULATE_CRASH)
        return result;

restore:
    /* Failed initialization has not published callbacks. */
    if (loader->protect(loader->ctx, base, module->image_size, 6) != Z63_OK ||
        loader->check_mapping(loader->ctx, base, module->image_size, 6) != 1) {
        if (!*(volatile uint32_t *)0xa165f0198ULL) {
            *(volatile uint32_t *)0xa165f0198ULL = 0x203u;
            *(volatile uint32_t *)0xa165f019cULL = (uint32_t)result;
        }
        return Z63_EXEC_SIMULATE_CRASH;
    }
    return result;
}

z63_status_t z63rt_c201_prepare(const z63rt_loader_t *loader, z63rt_platform_t *out)
{
    /* This Port uses the isolated C2.01 QEMU profile. Native services and
     * descriptor hooks remain confined to the firmware-specific Port. */
    if (!loader || !out || out->abi != Z63RT_PLATFORM_ABI || out->size != sizeof(*out) ||
        (uintptr_t)loader->module_image != 0x40a30000ULL || memcmp(&loader->identity, &target, sizeof(target)))
        return Z63_ERR_DENIED;
    c201_clear_stale_hooks();
    int32_t (*delay)(uint32_t) = (int32_t (*)(uint32_t))0x4018ddc8ULL;
    for (unsigned i = 0; i < 100u; ++i) {
        if (*(const volatile uint32_t *)0xa035cef28ULL == 1u &&
            *(const volatile uint32_t *)0xa035cef40ULL == 0u &&
            *(const volatile uint32_t *)0xa0291a7f0ULL == 0x03f70002u &&
            *(const volatile uintptr_t *)0xa0291a840ULL == 0xa028cd750ULL &&
            *(const volatile uint16_t *)0xa028cd770ULL == 24u &&
            ((const void *(*)(void))0x403ee214ULL)() != NULL)
            break;
        if (delay(100) != 0)
            break;
    }
    (void)delay(1000);
    if (*(const volatile uint32_t *)0xa035cef28ULL != 1u ||
        *(const volatile uint32_t *)0xa035cef40ULL != 0u)
        return Z63_ERR_DENIED;
    z63_c201_bindings_t bindings = {.log_write = loader->log_write};
    if (c201_services_prepare(loader, &bindings) != Z63_OK)
        return Z63_ERR_DENIED;
    /* Load the optional bundled Chinese font after card services are ready.
     * A missing or invalid resource leaves the stock font table active. */
    (void)font_ext_apply(1u);
    memset(out, 0, sizeof(*out));
    out->abi = Z63RT_PLATFORM_ABI;
    out->size = sizeof(*out);
    out->publish = c201_services_publish;
    if (loader->protect)
        out->execute = execute_module;
    z63_status_t status = z63_c201_build_host_ops(&bindings, &out->host, &out->caps);
    if (status == Z63_OK && loader->module_state)
        out->caps |= ZMOD_CAP_BLE;
    return status;
}
