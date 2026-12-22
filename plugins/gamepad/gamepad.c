/* Gamepad-mode menu switch and C2.01 switch-state poller.
 *
 * The camera's live switch masks are the three words at 0xa0336bc10
 * (stride 0x14): SW0 has the directional pad / AF-ON / shutter bits,
 * SW1 has MENU/DELETE/OK/..., SW2 has the sub-selector / FN2/3/4 bits.
 * C2.01 code constructs that address in the switch-state builder at
 * 0x40d2ad70.  Interception (clearing the masks after consuming them)
 * is intentionally left for the QEMU-verified hook in the Port. */
#include "gamepad.h"

#define TAG "gamepad"

static const z63_api_t *services;
static uint32_t enabled;
static uint32_t last_sw[3];
static int poll_registered;

#define SW_STATE_BASE 0xa0336bc10ULL
#define SW_STRIDE 0x14u
#define SW_COUNT 3u
#define SW1_DELETE 0x4000u
#define POLL_MS 100u

/* The switch service calls its handler through the callback slot at
 * 0xa0336bbf8 (the service object is 0xa0336bbb0, handler at +0x48).
 * The stock handler is 0x40d2ad70. While gamepad mode is on, put our
 * function in that slot: it consumes the switch event and never runs the
 * stock UI handling.  The raw per-bank masks live at 0xa0336be8c. */
#define SW_CALLBACK_SLOT 0xa0336bbf8ULL
#define SW_STOCK_HANDLER 0x40d2ad70ULL
#define SW_SOURCE_BASE 0xa0336be8cULL
#define SW_SOURCE_STRIDE 4u
#define SW_KEY_EVENT_BIT 1u

static void save_config(void);
static z63_status_t register_menu(void);

static uint32_t sw_source_read(unsigned bank)
{
    const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)
        (SW_SOURCE_BASE + (uintptr_t)bank * SW_SOURCE_STRIDE);
    return *p;
}

static void sw_snapshot(void)
{
    for (unsigned i = 0; i < SW_COUNT; ++i) {
        last_sw[i] = sw_source_read(i);
    }
}

typedef void (*switch_handler_fn)(uint32_t);

static void log_edges(const uint32_t edge[SW_COUNT]);
static void gamepad_switch_hook(uint32_t event);

static void install_switch_hook(void)
{
    volatile uint64_t *slot = (volatile uint64_t *)(uintptr_t)SW_CALLBACK_SLOT;
    uint64_t want = (uint64_t)(uintptr_t)&gamepad_switch_hook;
    if (*slot != want) {
        *slot = want;
    }
}

static void restore_switch_hook(void)
{
    volatile uint64_t *slot = (volatile uint64_t *)(uintptr_t)SW_CALLBACK_SLOT;
    if (*slot == (uint64_t)(uintptr_t)&gamepad_switch_hook) {
        *slot = SW_STOCK_HANDLER;
    }
}

static void gamepad_switch_hook(uint32_t event)
{
    if (!enabled || (event & SW_KEY_EVENT_BIT) == 0u) {
        ((switch_handler_fn)(uintptr_t)SW_STOCK_HANDLER)(event);
        return;
    }
    uint32_t edge[SW_COUNT];
    for (unsigned i = 0; i < SW_COUNT; ++i) {
        uint32_t current = sw_source_read(i);
        edge[i] = current & ~last_sw[i];
        last_sw[i] = current;
    }
    if ((edge[1] & SW1_DELETE) != 0u) {
        enabled = 0;
        save_config();
        restore_switch_hook();
        (void)register_menu();
        (void)services->log_write(2, TAG, "Gamepad mode disabled by Delete");
        return;
    }
    if ((edge[0] | edge[1] | edge[2]) != 0u) {
        log_edges(edge);
    }
    /* Let the stock handler advance the key-scan pipeline, but restore the
     * derived UI state afterwards so the key is not visible to the camera. */
    enum { SW_STATE_WORDS = (SW_SOURCE_BASE - SW_STATE_BASE) / 4u };
    uint32_t saved[SW_STATE_WORDS];
    volatile uint32_t *state = (volatile uint32_t *)(uintptr_t)SW_STATE_BASE;
    for (unsigned i = 0; i < SW_STATE_WORDS; ++i) {
        saved[i] = state[i];
    }
    volatile uint64_t *notify_op = (volatile uint64_t *)(uintptr_t)0xa0282fc08ULL;
    uint64_t saved_notify_op = *notify_op;
    *notify_op = 0x40d2b5acULL;  /* a bare ret gadget */
    ((switch_handler_fn)(uintptr_t)SW_STOCK_HANDLER)(event);
    *notify_op = saved_notify_op;
    for (unsigned i = 0; i < SW_STATE_WORDS; ++i) {
        state[i] = saved[i];
    }
}

static void log_edges(const uint32_t edge[SW_COUNT])
{
    static const char digits[] = "0123456789abcdef";
    char buf[64];
    unsigned p = 0;
    buf[p++] = 'e';
    buf[p++] = 'd';
    buf[p++] = 'g';
    buf[p++] = 'e';
    for (unsigned i = 0; i < SW_COUNT; ++i) {
        buf[p++] = ' ';
        buf[p++] = (char)('0' + i);
        buf[p++] = '=';
        for (int shift = 28; shift >= 0; shift -= 4) {
            buf[p++] = digits[(edge[i] >> (unsigned)shift) & 0xfu];
        }
    }
    buf[p] = '\0';
    (void)services->log_write(2, TAG, buf);
}

static void switch_tick(void *ctx)
{
    (void)ctx;
    if (enabled) {
        install_switch_hook();  /* the service can re-register its handler */
    }
}

static void load_config(void)
{
    char buf[16];
    int32_t fd = services->file_open(Z63_GAMEPAD_CONFIG_PATH, Z63_O_RDONLY);
    if (fd < 0) {
        return;
    }
    int32_t n = services->file_read(fd, buf, (int32_t)sizeof(buf));
    (void)services->file_close(fd);
    if (n >= 6 && buf[0] == 'm' && buf[1] == 'o' && buf[2] == 'd' &&
        buf[3] == 'e' && buf[4] == '=' && (buf[5] == '0' || buf[5] == '1') &&
        (n == 6 || buf[6] == '\n' || buf[6] == '\r')) {
        enabled = (uint32_t)(buf[5] - '0');
    }
}

static void save_config(void)
{
    char line[8] = "mode=0\n";
    line[5] = (char)('0' + enabled);
    int32_t fd = services->file_open(
        Z63_GAMEPAD_CONFIG_PATH, Z63_O_WRONLY | Z63_O_CREAT | Z63_O_TRUNC);
    if (fd < 0) {
        (void)services->log_write(3, TAG, "Could not open gamepad config");
        return;
    }
    int32_t written = services->file_write(fd, line, 7);
    z63_status_t closed = services->file_close(fd);
    if (written != 7 || closed != Z63_OK) {
        (void)services->log_write(3, TAG, "Could not save gamepad config");
    }
}

static z63_status_t register_menu(void);

static void on_change(uint32_t value, void *ctx)
{
    (void)ctx;
    if (value > 1u) {
        return;
    }
    enabled = value;
    sw_snapshot();
    save_config();
    if (enabled) {
        install_switch_hook();
    } else {
        restore_switch_hook();
    }
    (void)register_menu();
    (void)services->log_write(2, TAG, enabled ? "Gamepad mode enabled" :
                                             "Gamepad mode disabled");
}

static z63_status_t register_menu(void)
{
    static const char *const options[] = {"关闭", "开启"};
    const z63_menu_item_t item = {
        "gamepad.mode", "游戏手柄模式", 2u, enabled, options, on_change, NULL
    };
    return services->menu_register_item(&item);
}

int z63_gamepad_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    if (ctx != NULL && (ctx->flags & Z63_MOD_FLAG_UNLOAD) != 0u) {
        restore_switch_hook();
        if (poll_registered && services != NULL) {
            (void)services->task_poll_register(NULL, (void *)&enabled, 0u);
        }
        poll_registered = 0;
        return Z63_OK;
    }
    if (api == NULL || api->abi_version < ZMOD_ABI_VERSION_1 ||
        api->struct_size < offsetof(z63_api_t, menu_register_item) +
                            sizeof(api->menu_register_item)) {
        return Z63_ERR_UNSUPPORTED;
    }
    if (api->struct_size < offsetof(z63_api_t, task_poll_register) +
                               sizeof(api->task_poll_register)) {
        return Z63_ERR_UNSUPPORTED;
    }
    if ((api->caps & Z63_GAMEPAD_REQUIRED_CAPS) != Z63_GAMEPAD_REQUIRED_CAPS ||
        api->log_write == NULL || api->file_open == NULL || api->file_read == NULL ||
        api->file_write == NULL || api->file_close == NULL ||
        api->menu_register_item == NULL || api->task_poll_register == NULL) {
        return Z63_ERR_DENIED;
    }
    services = api;
    enabled = 0;
    load_config();
    sw_snapshot();
    z63_status_t status = register_menu();
    if (status != Z63_OK) {
        return status;
    }
    if (!poll_registered) {
        status = api->task_poll_register(switch_tick, (void *)&enabled, POLL_MS);
        if (status != Z63_OK) {
            (void)services->log_write(3, TAG, "Could not register switch poll");
            return status;
        }
        poll_registered = 1;
    }
    return Z63_OK;
}

#if defined(__APPLE__) && (defined(__GNUC__) || defined(__clang__))
__attribute__((weak))
#endif
int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    return z63_gamepad_entry(api, ctx);
}
