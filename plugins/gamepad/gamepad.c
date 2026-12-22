/* Gamepad-mode menu switch. Input interception is wired in the C2.01 Port;
 * this module owns the persisted user choice and the Z63RT menu entry. */
#include "gamepad.h"

#define TAG "gamepad"

static const z63_api_t *services;
static uint32_t enabled;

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
    save_config();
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
    (void)ctx;
    if (api == NULL || api->abi_version < ZMOD_ABI_VERSION_1 ||
        api->struct_size < offsetof(z63_api_t, menu_register_item) +
                            sizeof(api->menu_register_item)) {
        return Z63_ERR_UNSUPPORTED;
    }
    if ((api->caps & Z63_GAMEPAD_REQUIRED_CAPS) != Z63_GAMEPAD_REQUIRED_CAPS ||
        api->log_write == NULL || api->file_open == NULL || api->file_read == NULL ||
        api->file_write == NULL || api->file_close == NULL ||
        api->menu_register_item == NULL) {
        return Z63_ERR_DENIED;
    }
    services = api;
    enabled = 0;
    load_config();
    return register_menu();
}

#if defined(__APPLE__) && (defined(__GNUC__) || defined(__clang__))
__attribute__((weak))
#endif
int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    return z63_gamepad_entry(api, ctx);
}
