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
#define POLL_MS 5u

/* The switch service calls its handler through the callback slot at
 * 0xa0336bbf8 (the service object is 0xa0336bbb0, handler at +0x48).
 * The stock handler is 0x40d2ad70. While gamepad mode is on, put our
 * function in that slot: it consumes the switch event and never runs the
 * stock UI handling.  The raw per-bank masks live at 0xa0336be8c. */
#define SW_CALLBACK_SLOT 0xa0336bbf8ULL
#define SW_STOCK_HANDLER 0x40d2ad70ULL
#define SW_PREV_BASE 0xa0336be8cULL   /* x21: previous switch snapshot */
#define SW_RAW_BASE 0xa0336bdacULL     /* x26: next raw switch snapshot */
#define SW_SOURCE_STRIDE 4u
#define SW_KEY_EVENT_BIT 1u

/* Shutter contacts reach EXPEED separately from the MCU switch report:
 * GPIO line objects 0xa0280c208/0xa0280c230 (INTID 59/60, pins 4/5) hold
 * callback 0x40fc7d7c at +0x10.  The MCU report still carries the
 * RELEASE_HALF/RELEASE_ON bits in SW0 for our BLE payload, but the stock
 * callback performs the shutter/photo-mode action.  Swap the two callback
 * pointers while gamepad mode is enabled and swallow the call. */
#define SHUTTER_CB_SLOT_59 0xa0280c220ULL
#define SHUTTER_CB_SLOT_60 0xa0280c248ULL
#define SHUTTER_STOCK_CB 0x40fc7d7cULL
static void shutter_gpio_hook(uint32_t intid, uint32_t level);

/* Manufacturer advertisement (company 0xffff), 24 B (ver=3):
 * "Z6P" ver=3, seq:u16, sw0:u32, sw1:u32, sw2:u32,
 * main_dial:s16, sub_dial:s16, reserved:s16 (little endian).
 * sw0 has SW0_DOWN etc and RELEASE_HALF 0x80000000 / RELEASE_ON 0x40000000.
 * main_dial / sub_dial are the cumulative detent counters at x26+16/+20
 * (0xa0336bdbc / 0xa0336bdc0, ID_ROTSW0/1, verified from 0x40d2b02c..0x40d2b064). */
#define GAMEPAD_ADV_INTERVAL_US 20000u  /* ADV_IND (connectable) allows 20ms; NONCONN min is 100ms */
#define GAMEPAD_ADV_PAYLOAD_LEN 24u
#define SW_MAIN_DIAL_OFF 16u  /* 0xa0336bdbc: rear/main command dial */
#define SW_SUB_DIAL_OFF  20u  /* 0xa0336bdc0: front/sub command dial */

static uint32_t ble_masks[3];
static int16_t ble_dials[2];
static int16_t last_dials[2];
static uint16_t ble_seq;
static uint8_t ble_pending = 1;
static uint8_t ble_active;

/* The stock task polling loop (0x40327680) sleeps 50 ms per iteration:
 *   mov w19, #0x32 ; ... ; bl sleep(w0=w19) ; b loop
 * Shorten that immediate to 5 ms while gamepad mode is enabled so the
 * BLE HCI state machine and task polls run every stock iteration.  The
 * instruction is patched through the same executable alias the Port uses. */
#define STOCK_POLL_SLEEP_VA 0x40327684ULL
#define STOCK_POLL_SLEEP_ORIG 0x52800653u  /* mov w19,#0x32 */
#define STOCK_POLL_SLEEP_FAST 0x528000b3u  /* mov w19,#0x5 */
#define STOCK_TEXT_ALIAS_DELTA 0x9d5a00000ULL
static uint8_t poll_sleep_patched;

static void save_config(void);
static z63_status_t register_menu(void);

static uint32_t sw_raw_read(unsigned bank)
{
    const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)
        (SW_RAW_BASE + (uintptr_t)bank * SW_SOURCE_STRIDE);
    return *p;
}

static int16_t sw_dial_read(uintptr_t off)
{
    const volatile int32_t *p = (const volatile int32_t *)(uintptr_t)(SW_RAW_BASE + off);
    return (int16_t)(*p & 0xffff);
}

static void sw_snapshot(void)
{
    for (unsigned i = 0; i < SW_COUNT; ++i) {
        last_sw[i] = sw_raw_read(i);
    }
    last_dials[0] = sw_dial_read(SW_MAIN_DIAL_OFF);
    last_dials[1] = sw_dial_read(SW_SUB_DIAL_OFF);
}

typedef void (*switch_handler_fn)(uint32_t);

static void gamepad_switch_hook(uint32_t event);

static void install_fast_poll(void)
{
    if (poll_sleep_patched) return;
    volatile uint32_t *va = (volatile uint32_t *)(uintptr_t)STOCK_POLL_SLEEP_VA;
    if (*va == STOCK_POLL_SLEEP_ORIG) {
        volatile uint32_t *alias = (volatile uint32_t *)(uintptr_t)
            (STOCK_POLL_SLEEP_VA + STOCK_TEXT_ALIAS_DELTA);
        *alias = STOCK_POLL_SLEEP_FAST;
        __asm__ volatile("dc cvau, %0\n dsb ish\n ic ivau, %1\n dsb ish\n isb"
                         :: "r"(alias), "r"(va) : "memory");
        poll_sleep_patched = 1;
    } else if (*va == STOCK_POLL_SLEEP_FAST) {
        poll_sleep_patched = 1;
    }
}

static void restore_fast_poll(void)
{
    if (!poll_sleep_patched) return;
    volatile uint32_t *va = (volatile uint32_t *)(uintptr_t)STOCK_POLL_SLEEP_VA;
    if (*va == STOCK_POLL_SLEEP_FAST) {
        volatile uint32_t *alias = (volatile uint32_t *)(uintptr_t)
            (STOCK_POLL_SLEEP_VA + STOCK_TEXT_ALIAS_DELTA);
        *alias = STOCK_POLL_SLEEP_ORIG;
        __asm__ volatile("dc cvau, %0\n dsb ish\n ic ivau, %1\n dsb ish\n isb"
                         :: "r"(alias), "r"(va) : "memory");
    }
    poll_sleep_patched = 0;
}

static void install_switch_hook(void)
{
    install_fast_poll();
    volatile uint64_t *slot = (volatile uint64_t *)(uintptr_t)SW_CALLBACK_SLOT;
    uint64_t want = (uint64_t)(uintptr_t)&gamepad_switch_hook;
    if (*slot != want) {
        *slot = want;
    }
    volatile uint64_t *cb59 = (volatile uint64_t *)(uintptr_t)SHUTTER_CB_SLOT_59;
    volatile uint64_t *cb60 = (volatile uint64_t *)(uintptr_t)SHUTTER_CB_SLOT_60;
    uint64_t hook = (uint64_t)(uintptr_t)&shutter_gpio_hook;
    if (*cb59 == SHUTTER_STOCK_CB) *cb59 = hook;
    if (*cb60 == SHUTTER_STOCK_CB) *cb60 = hook;
}

static void restore_switch_hook(void)
{
    volatile uint64_t *slot = (volatile uint64_t *)(uintptr_t)SW_CALLBACK_SLOT;
    if (*slot == (uint64_t)(uintptr_t)&gamepad_switch_hook) {
        *slot = SW_STOCK_HANDLER;
    }
    volatile uint64_t *cb59 = (volatile uint64_t *)(uintptr_t)SHUTTER_CB_SLOT_59;
    volatile uint64_t *cb60 = (volatile uint64_t *)(uintptr_t)SHUTTER_CB_SLOT_60;
    if (*cb59 == (uint64_t)(uintptr_t)&shutter_gpio_hook) *cb59 = SHUTTER_STOCK_CB;
    if (*cb60 == (uint64_t)(uintptr_t)&shutter_gpio_hook) *cb60 = SHUTTER_STOCK_CB;
    restore_fast_poll();
}

static void shutter_gpio_hook(uint32_t intid, uint32_t level)
{
    if (enabled && (intid == 59u || intid == 60u)) {
        return;
    }
    ((void (*)(uint32_t, uint32_t))(uintptr_t)SHUTTER_STOCK_CB)(intid, level);
}

static void stop_ble_adv(void)
{
    if (ble_active && services->ble != NULL && services->ble_session != NULL) {
        (void)services->ble->adv_stop(services->ble_session);
    }
    ble_active = 0;
}

static int ble_send_masks(void)
{
    if (services->ble == NULL || services->ble_session == NULL) return 0;
    z63_ble_adv_req_t req = {0};
    req.struct_size = sizeof(req);
    req.flags = Z63_BLE_ADV_F_CONNECTABLE;
    req.interval_us = GAMEPAD_ADV_INTERVAL_US;
    req.company_id = 0xffff;
    req.payload_len = GAMEPAD_ADV_PAYLOAD_LEN;
    req.payload[0] = 'Z'; req.payload[1] = '6'; req.payload[2] = 'P';
    req.payload[3] = 3;
    req.payload[4] = (uint8_t)(ble_seq & 0xff);
    req.payload[5] = (uint8_t)(ble_seq >> 8);
    for (unsigned i = 0; i < SW_COUNT; ++i) {
        uint32_t v = ble_masks[i];
        req.payload[6 + i * 4] = (uint8_t)v;
        req.payload[7 + i * 4] = (uint8_t)(v >> 8);
        req.payload[8 + i * 4] = (uint8_t)(v >> 16);
        req.payload[9 + i * 4] = (uint8_t)(v >> 24);
    }
    uint16_t d0 = (uint16_t)ble_dials[0];
    uint16_t d1 = (uint16_t)ble_dials[1];
    req.payload[18] = (uint8_t)(d0 & 0xffu);
    req.payload[19] = (uint8_t)(d0 >> 8);
    req.payload[20] = (uint8_t)(d1 & 0xffu);
    req.payload[21] = (uint8_t)(d1 >> 8);
    req.payload[22] = 0u;
    req.payload[23] = 0u;
    if (services->ble->adv_set(services->ble_session, &req) != Z63_OK) return 0;
    ble_active = 1;
    ble_pending = 0;
    ++ble_seq;
    return 1;
}

static void gamepad_switch_hook(uint32_t event)
{
    if (!enabled || (event & SW_KEY_EVENT_BIT) == 0u) {
        ((switch_handler_fn)(uintptr_t)SW_STOCK_HANDLER)(event);
        return;
    }
    uint32_t edge[SW_COUNT];
    uint32_t current[SW_COUNT];
    uint32_t changed[SW_COUNT];
    for (unsigned i = 0; i < SW_COUNT; ++i) {
        current[i] = sw_raw_read(i);
        edge[i] = current[i] & ~last_sw[i];
        changed[i] = current[i] ^ last_sw[i];
        last_sw[i] = current[i];
    }
    /* The stock handler's block0 ends with memcpy(x21=xprev, x26=raw, 0x34).
     * Reproduce only that state advance so the next scan is armed, without
     * running the notification/dispatch path that would open the camera UI. */
    volatile uint32_t *prev = (volatile uint32_t *)(uintptr_t)SW_PREV_BASE;
    volatile uint32_t *raw = (volatile uint32_t *)(uintptr_t)SW_RAW_BASE;
    for (unsigned i = 0; i < 0x34u / 4u; ++i) {
        prev[i] = raw[i];
    }
    if ((edge[1] & SW1_DELETE) != 0u) {
        enabled = 0;
        save_config();
        restore_switch_hook();
        stop_ble_adv();
        (void)register_menu();
        (void)services->log_write(2, TAG, "Gamepad mode disabled by Delete");
        return;
    }
    int16_t dials[2];
    dials[0] = sw_dial_read(SW_MAIN_DIAL_OFF);
    dials[1] = sw_dial_read(SW_SUB_DIAL_OFF);
    int dial_changed = (dials[0] != last_dials[0]) || (dials[1] != last_dials[1]);
    last_dials[0] = dials[0];
    last_dials[1] = dials[1];
    if ((changed[0] | changed[1] | changed[2]) != 0u || dial_changed) {
        for (unsigned i = 0; i < SW_COUNT; ++i) {
            ble_masks[i] = current[i];
        }
        ble_dials[0] = dials[0];
        ble_dials[1] = dials[1];
        ble_pending = 1;  /* switch_tick (host task) sends this within 5ms */
    }
}


static void switch_tick(void *ctx)
{
    (void)ctx;
    if (!enabled) {
        return;
    }
    install_switch_hook();  /* the service can re-register its handler */
    /* Fallback poll catches switches (e.g. Fn1/Fn2) and command dials that
     * update SW_RAW_BASE without invoking the switch callback with bit 0. */
    uint32_t diff = 0u;
    uint32_t cur[SW_COUNT];
    for (unsigned i = 0; i < SW_COUNT; ++i) {
        cur[i] = sw_raw_read(i);
        diff |= cur[i] ^ ble_masks[i];
    }
    int16_t d0 = sw_dial_read(SW_MAIN_DIAL_OFF);
    int16_t d1 = sw_dial_read(SW_SUB_DIAL_OFF);
    if (diff != 0u || d0 != ble_dials[0] || d1 != ble_dials[1]) {
        for (unsigned i = 0; i < SW_COUNT; ++i) {
            ble_masks[i] = cur[i];
            last_sw[i] = cur[i];
        }
        ble_dials[0] = d0;
        ble_dials[1] = d1;
        last_dials[0] = d0;
        last_dials[1] = d1;
        ble_pending = 1;
    }
    if (ble_pending || !ble_active) (void)ble_send_masks();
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
        for (unsigned i = 0; i < SW_COUNT; ++i) {
            ble_masks[i] = sw_raw_read(i);
        }
        ble_dials[0] = sw_dial_read(SW_MAIN_DIAL_OFF);
        ble_dials[1] = sw_dial_read(SW_SUB_DIAL_OFF);
        ble_pending = 1;
        install_switch_hook();
    } else {
        restore_switch_hook();
        stop_ble_adv();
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
        stop_ble_adv();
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
                               sizeof(api->task_poll_register) ||
        api->struct_size < offsetof(z63_api_t, ble_session) +
                               sizeof(api->ble_session)) {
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
