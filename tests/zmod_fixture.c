/* Boot gate: log a greeting and expose a read-only native status page. Built for host tests and AArch64 PIE .zmod v1.
 * Includes a const pointer table (z63_hello_banners) so -fPIE emits real
 * R_AARCH64_RELATIVE relocations in .data.rel.ro verified by elf_to_zmod.py and zmod_loader.c. */
#include "zmod_abi.h"

typedef struct z63_hello_banner {
    const char *tag;
    const char *msg;
} z63_hello_banner_t;

const z63_hello_banner_t z63_hello_banners[2] = {
    { "hello", "Hello from Z6III-runtime hello.zmod (APP)" },
    { "hello", "Hello from Z6III-runtime hello.zmod (EXT)" }
};

/* The native list handles OK/back. Neither row changes any setting. */
static void hello_ack(uint32_t value, void *ctx)
{
    (void)value;
    (void)ctx;
}

static const char *const hello_rows[] = {"Hello! Z63RT OK", "返回"};

int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    const z63_hello_banner_t *banner;
    unsigned idx;

    if (ctx && (ctx->flags & Z63_MOD_FLAG_UNLOAD)) return Z63_OK;
    if (api == NULL || api->abi_version < ZMOD_ABI_VERSION_1) {
        return Z63_ERR_UNSUPPORTED;
    }
    if ((api->caps & ZMOD_CAP_LOG) == 0 || api->log_write == NULL) {
        return Z63_ERR_DENIED;
    }
    idx = (ctx != NULL && ctx->kind == ZMOD_KIND_EXT) ? 1u : 0u;
    banner = &z63_hello_banners[idx];
    if (api->log_write(1u, banner->tag, banner->msg) != Z63_OK) {
        return Z63_ERR_IO;
    }
    /* Keep the log-only host fixture usable without UI services. */
    if (!(api->caps & ZMOD_CAP_UI_MENU)) return Z63_OK;
    if (api->struct_size < offsetof(z63_api_t, menu_register_item) +
            sizeof(api->menu_register_item) || !api->menu_register_item)
        return Z63_ERR_UNSUPPORTED;
    const z63_menu_item_t item = {
        .id = "hello.status",
        .label = "Hello",
        .option_count = sizeof(hello_rows) / sizeof(hello_rows[0]),
        .option_labels = hello_rows,
        .on_change = hello_ack,
    };
    return api->menu_register_item(&item);
}
