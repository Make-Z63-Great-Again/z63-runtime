#include "keymap.h"

#include <cmath>
#include <cstring>
#include <Arduino.h>
#include <Preferences.h>
#include <USBHIDGamepad.h>
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static constexpr uint32_t MAP_VERSION = 1u;

static const Binding kDefaultBindings[] = {
    // Face & shoulders
    { XT_A,          1, 0x00000001u }, // SW1_OK
    { XT_A,          0, 0x40000000u }, // SW0_RELEASE_ON
    { XT_B,          0, 0x00200000u }, // SW0_AF_ON
    { XT_X,          1, 0x00000002u }, // SW1_PLAY
    { XT_Y,          1, 0x00000080u }, // SW1_INFO
    { XT_Y,          1, 0x00000400u }, // SW1_I
    { XT_LB,         0, 0x00004000u }, // SW0_FUNCTION
    { XT_RB,         1, 0x00000008u }, // SW1_ZOOM
    { XT_LT,         0, 0x80000000u }, // SW0_RELEASE_HALF
    { XT_RT,         1, 0x00002000u }, // SW1_MOVIE
    { XT_VIEW,       1, 0x00000004u }, // SW1_THUMBNAIL
    { XT_MENU,       1, 0x00008000u }, // SW1_MENU
    { XT_L3,         0, 0x00008000u }, // SW0_CENTER
    { XT_R3,         2, 0x00008000u }, // SW2_SS_CENTER
    { XT_GUIDE,      2, 0x00100000u }, // SW2_DISP

    // D-Pad <- SW0 multi-selector (cardinal + diagonals)
    { XT_DPAD_UP,    0, 0x0000002Au }, // UP | RIGHT_UP | LEFT_UP
    { XT_DPAD_DOWN,  0, 0x00000015u }, // DOWN | RIGHT_DOWN | LEFT_DOWN
    { XT_DPAD_LEFT,  0, 0x00000043u }, // LEFT | LEFT_UP | LEFT_DOWN
    { XT_DPAD_RIGHT, 0, 0x0000008Cu }, // RIGHT | RIGHT_UP | RIGHT_DOWN

    // Right Stick <- SW2 sub-selector (cardinal + diagonals)
    { XT_RS_UP,      2, 0x0000002Au }, // SS_UP | SS_RIGHT_UP | SS_LEFT_UP
    { XT_RS_DOWN,    2, 0x00000015u }, // SS_DOWN | SS_RIGHT_DOWN | SS_LEFT_DOWN
    { XT_RS_LEFT,    2, 0x00000043u }, // SS_LEFT | SS_LEFT_UP | SS_LEFT_DOWN
    { XT_RS_RIGHT,   2, 0x0000008Cu }, // SS_RIGHT | SS_RIGHT_UP | SS_RIGHT_DOWN

    // Gyro zero/clutch <- EXP_CORRECT (exposure comp button)
    { XT_GYRO_ZERO,  0, 0x00000400u }, // SW0_EXP_CORRECT
};

static const GyroConfig kDefaultGyro = {
    1,    // enabled
    0,    // x_axis
    1,    // y_axis
    1,    // x_sign (rear/main dial invert)
    1,    // y_sign (front/sub dial invert)
    120,  // deadzone slot reused as dial pulse duration (ms per click)
    75,   // scale slot reused as dial stick strength (%)
};

static portMUX_TYPE g_map_mux = portMUX_INITIALIZER_UNLOCKED;
static Binding g_bindings[MAX_BINDINGS];
static size_t g_binding_count = 0;
static uint8_t g_usb_mode = USB_MODE_XINPUT;
static GyroConfig g_gyro = kDefaultGyro;
static float g_bias[3] = {0.0f, 0.0f, 0.0f};
static float g_ema[3] = {0.0f, 0.0f, 0.0f};
static int16_t g_still_ref[3] = {0, 0, 0};
static uint32_t g_still_ms = 0;
static bool g_bias_init = false;

// Right-stick analog source (0=off, 1=dials, 2=gyro) pulse state.
static bool g_dial_init = false;
static int8_t g_dial_prev[2] = {0, 0};
static int8_t g_dial_dir[2] = {0, 0};
static uint32_t g_dial_end[2] = {0, 0};

static void save_gyro_locked(void) {
    GyroConfig copy;
    portENTER_CRITICAL(&g_map_mux);
    copy = g_gyro;
    portEXIT_CRITICAL(&g_map_mux);

    Preferences prefs;
    if (!prefs.begin("z6p", false)) return;
    prefs.putBytes("gyro", &copy, sizeof(copy));
    prefs.end();
}

static void save_bindings_locked(void) {
    Binding copy[MAX_BINDINGS];
    size_t count = 0;
    portENTER_CRITICAL(&g_map_mux);
    count = g_binding_count;
    memcpy(copy, g_bindings, count * sizeof(Binding));
    portEXIT_CRITICAL(&g_map_mux);

    Preferences prefs;
    if (!prefs.begin("z6p", false)) return;
    prefs.putUInt("map_ver", MAP_VERSION);
    prefs.putUChar("map_cnt", (uint8_t)count);
    if (count > 0) {
        prefs.putBytes("map_data", copy, count * sizeof(Binding));
    } else {
        prefs.remove("map_data");
    }
    prefs.end();
}

static void load_defaults_in_ram(void) {
    const size_t n = sizeof(kDefaultBindings) / sizeof(kDefaultBindings[0]);
    portENTER_CRITICAL(&g_map_mux);
    g_binding_count = n <= MAX_BINDINGS ? n : MAX_BINDINGS;
    memcpy(g_bindings, kDefaultBindings, g_binding_count * sizeof(Binding));
    portEXIT_CRITICAL(&g_map_mux);
}

void keymap_init(void) {
    Preferences prefs;
    bool loaded = false;
    bool gyro_loaded = false;
    if (prefs.begin("z6p", true)) {
        uint8_t m = prefs.getUChar("usb_mode", USB_MODE_XINPUT);
        g_usb_mode = (m == USB_MODE_HID) ? USB_MODE_HID : USB_MODE_XINPUT;

        if (prefs.getBytesLength("gyro") == sizeof(GyroConfig)) {
            GyroConfig gc;
            if (prefs.getBytes("gyro", &gc, sizeof(gc)) == sizeof(gc) &&
                gc.enabled <= 2 && gc.x_axis < 3 && gc.y_axis < 3 &&
                (gc.x_sign == 1 || gc.x_sign == -1) &&
                (gc.y_sign == 1 || gc.y_sign == -1) &&
                gc.scale >= 10) {
                portENTER_CRITICAL(&g_map_mux);
                g_gyro = gc;
                portEXIT_CRITICAL(&g_map_mux);
                gyro_loaded = true;
            }
        }

        uint32_t ver = prefs.getUInt("map_ver", 0);
        uint8_t cnt = prefs.getUChar("map_cnt", 0);
        if (ver == MAP_VERSION && cnt <= MAX_BINDINGS) {
            size_t expected = (size_t)cnt * sizeof(Binding);
            if (cnt == 0) {
                portENTER_CRITICAL(&g_map_mux);
                g_binding_count = 0;
                portEXIT_CRITICAL(&g_map_mux);
                loaded = true;
            } else if (prefs.getBytesLength("map_data") == expected) {
                Binding tmp[MAX_BINDINGS];
                if (prefs.getBytes("map_data", tmp, expected) == expected) {
                    bool ok = true;
                    for (size_t i = 0; i < cnt; ++i) {
                        if (tmp[i].target >= XT_COUNT || tmp[i].bank > 2) {
                            ok = false;
                            break;
                        }
                    }
                    if (ok) {
                        portENTER_CRITICAL(&g_map_mux);
                        g_binding_count = cnt;
                        memcpy(g_bindings, tmp, expected);
                        portEXIT_CRITICAL(&g_map_mux);
                        loaded = true;
                    }
                }
            }
        }
        prefs.end();
    }

    if (!loaded) {
        load_defaults_in_ram();
        save_bindings_locked();
    }
    if (!gyro_loaded) {
        portENTER_CRITICAL(&g_map_mux);
        g_gyro = kDefaultGyro;
        portEXIT_CRITICAL(&g_map_mux);
        save_gyro_locked();
    }
}

void keymap_get_gyro(GyroConfig &out) {
    portENTER_CRITICAL(&g_map_mux);
    out = g_gyro;
    portEXIT_CRITICAL(&g_map_mux);
}

void keymap_gyro_feed(int16_t gx, int16_t gy, int16_t gz, uint32_t now_ms) {
    int16_t g[3] = {gx, gy, gz};
    portENTER_CRITICAL(&g_map_mux);
    if (!g_bias_init) {
        for (int i = 0; i < 3; ++i) {
            g_bias[i] = (float)g[i];
            g_ema[i] = (float)g[i];
            g_still_ref[i] = g[i];
        }
        g_still_ms = now_ms;
        g_bias_init = true;
        portEXIT_CRITICAL(&g_map_mux);
        return;
    }

    bool still = true;
    for (int i = 0; i < 3; ++i) {
        g_ema[i] = 0.55f * (float)g[i] + 0.45f * g_ema[i];
        int32_t d = (int32_t)g[i] - (int32_t)g_still_ref[i];
        if (d < 0) d = -d;
        if (d > 28) still = false;
    }

    if (still) {
        if ((uint32_t)(now_ms - g_still_ms) >= 500u) {
            for (int i = 0; i < 3; ++i) {
                g_bias[i] += 0.08f * ((float)g[i] - g_bias[i]);
            }
        }
    } else {
        for (int i = 0; i < 3; ++i) {
            g_still_ref[i] = g[i];
        }
        g_still_ms = now_ms;
    }
    portEXIT_CRITICAL(&g_map_mux);
}

void keymap_gyro_zero(int16_t gx, int16_t gy, int16_t gz) {
    int16_t g[3] = {gx, gy, gz};
    portENTER_CRITICAL(&g_map_mux);
    for (int i = 0; i < 3; ++i) {
        g_bias[i] = (float)g[i];
        g_ema[i] = (float)g[i];
        g_still_ref[i] = g[i];
    }
    g_still_ms = (uint32_t)millis();
    g_bias_init = true;
    // Also clear any active dial pulse on manual zero.
    g_dial_dir[0] = 0;
    g_dial_dir[1] = 0;
    portEXIT_CRITICAL(&g_map_mux);
}

void keymap_dial_feed(int8_t main_cnt, int8_t sub_cnt, uint32_t now_ms) {
    int8_t cur[2] = {main_cnt, sub_cnt};
    portENTER_CRITICAL(&g_map_mux);
    if (!g_dial_init) {
        g_dial_prev[0] = cur[0];
        g_dial_prev[1] = cur[1];
        g_dial_dir[0] = 0;
        g_dial_dir[1] = 0;
        g_dial_init = true;
        portEXIT_CRITICAL(&g_map_mux);
        return;
    }

    uint32_t pulse_ms = (g_gyro.deadzone >= 30u && g_gyro.deadzone <= 400u) ? g_gyro.deadzone : 120u;
    int8_t signs[2] = {g_gyro.x_sign, g_gyro.y_sign};

    for (int i = 0; i < 2; ++i) {
        // Camera accumulates detents monotonically (mod 256), so wrap-safe
        // signed delta captures every click with zero reverse bounce.
        uint8_t c = (uint8_t)cur[i];
        int8_t delta = (int8_t)(c - (uint8_t)g_dial_prev[i]);
        g_dial_prev[i] = cur[i];
        if (delta == 0 || g_gyro.enabled != 1) continue;
        int32_t ad = delta < 0 ? -(int32_t)delta : (int32_t)delta;
        uint32_t add_ms = (uint32_t)ad * pulse_ms;
        if (add_ms > 600u) add_ms = 600u;
        int8_t dir = (delta > 0 ? 1 : -1) * signs[i];
        if (g_dial_dir[i] == dir && (int32_t)(g_dial_end[i] - now_ms) > 0) {
            uint32_t new_end = g_dial_end[i] + add_ms;
            uint32_t max_end = now_ms + 600u;
            g_dial_end[i] = ((int32_t)(new_end - max_end) > 0) ? max_end : new_end;
        } else {
            g_dial_dir[i] = dir;
            g_dial_end[i] = now_ms + add_ms;
        }
    }
    portEXIT_CRITICAL(&g_map_mux);
}

bool keymap_dial_tick(uint32_t now_ms) {
    bool expired = false;
    portENTER_CRITICAL(&g_map_mux);
    if (g_gyro.enabled == 1) {
        for (int i = 0; i < 2; ++i) {
            if (g_dial_dir[i] != 0 && (int32_t)(now_ms - g_dial_end[i]) >= 0) {
                g_dial_dir[i] = 0;
                expired = true;
            }
        }
    }
    portEXIT_CRITICAL(&g_map_mux);
    return expired;
}

bool keymap_set_gyro(const GyroConfig &cfg) {
    if (cfg.enabled > 2 || cfg.x_axis >= 3 || cfg.y_axis >= 3 ||
        (cfg.x_sign != 1 && cfg.x_sign != -1) ||
        (cfg.y_sign != 1 && cfg.y_sign != -1) ||
        cfg.scale < 10) {
        return false;
    }
    portENTER_CRITICAL(&g_map_mux);
    g_gyro = cfg;
    if (cfg.enabled != 1) {
        g_dial_dir[0] = 0;
        g_dial_dir[1] = 0;
    }
    portEXIT_CRITICAL(&g_map_mux);
    save_gyro_locked();
    return true;
}

uint8_t keymap_get_usb_mode(void) {
    return g_usb_mode;
}

bool keymap_set_usb_mode(uint8_t mode) {
    if (mode != USB_MODE_XINPUT && mode != USB_MODE_HID) return false;
    g_usb_mode = mode;
    Preferences prefs;
    if (!prefs.begin("z6p", false)) return false;
    prefs.putUChar("usb_mode", mode);
    prefs.end();
    return true;
}

size_t keymap_copy_bindings(Binding *out, size_t max_out) {
    portENTER_CRITICAL(&g_map_mux);
    size_t n = g_binding_count < max_out ? g_binding_count : max_out;
    if (n > 0) memcpy(out, g_bindings, n * sizeof(Binding));
    portEXIT_CRITICAL(&g_map_mux);
    return n;
}

bool keymap_set_target(uint8_t target, uint8_t bank, uint32_t mask) {
    if (target >= XT_COUNT || bank > 2 || mask == 0) return false;
    if (bank == 0) mask &= ~SW0_MAIN_BIT;
    if (mask == 0) return false;

    portENTER_CRITICAL(&g_map_mux);
    size_t w = 0;
    for (size_t i = 0; i < g_binding_count; ++i) {
        if (g_bindings[i].target != target) {
            g_bindings[w++] = g_bindings[i];
        }
    }
    if (w >= MAX_BINDINGS) {
        portEXIT_CRITICAL(&g_map_mux);
        return false;
    }
    g_bindings[w++] = Binding{target, bank, mask};
    g_binding_count = w;
    portEXIT_CRITICAL(&g_map_mux);

    save_bindings_locked();
    return true;
}

bool keymap_add_target(uint8_t target, uint8_t bank, uint32_t mask) {
    if (target >= XT_COUNT || bank > 2 || mask == 0) return false;
    if (bank == 0) mask &= ~SW0_MAIN_BIT;
    if (mask == 0) return false;

    bool ok = false;
    portENTER_CRITICAL(&g_map_mux);
    bool merged = false;
    for (size_t i = 0; i < g_binding_count; ++i) {
        if (g_bindings[i].target == target && g_bindings[i].bank == bank) {
            g_bindings[i].mask |= mask;
            merged = true;
            ok = true;
            break;
        }
    }
    if (!merged && g_binding_count < MAX_BINDINGS) {
        g_bindings[g_binding_count++] = Binding{target, bank, mask};
        ok = true;
    }
    portEXIT_CRITICAL(&g_map_mux);

    if (ok) save_bindings_locked();
    return ok;
}

bool keymap_clear_target(uint8_t target) {
    if (target >= XT_COUNT) return false;

    portENTER_CRITICAL(&g_map_mux);
    size_t w = 0;
    for (size_t i = 0; i < g_binding_count; ++i) {
        if (g_bindings[i].target != target) {
            g_bindings[w++] = g_bindings[i];
        }
    }
    g_binding_count = w;
    portEXIT_CRITICAL(&g_map_mux);

    save_bindings_locked();
    return true;
}

void keymap_reset_defaults(void) {
    load_defaults_in_ram();
    portENTER_CRITICAL(&g_map_mux);
    g_gyro = kDefaultGyro;
    portEXIT_CRITICAL(&g_map_mux);
    save_bindings_locked();
    save_gyro_locked();
}

uint32_t keymap_eval_targets(uint32_t s0, uint32_t s1, uint32_t s2) {
    uint32_t sw[3] = { s0 & ~SW0_MAIN_BIT, s1, s2 };
    uint32_t active = 0;

    portENTER_CRITICAL(&g_map_mux);
    for (size_t i = 0; i < g_binding_count; ++i) {
        const Binding &b = g_bindings[i];
        if (b.target < XT_COUNT && b.bank < 3 && (sw[b.bank] & b.mask) != 0u) {
            active |= (1u << b.target);
        }
    }
    portEXIT_CRITICAL(&g_map_mux);

    return active;
}

static inline int16_t axis16(bool neg, bool pos) {
    if (pos && !neg) return 32767;
    if (neg && !pos) return -32768;
    return 0;
}

static inline int8_t axis8(bool neg, bool pos) {
    return (int8_t)((pos ? 127 : 0) - (neg ? 127 : 0));
}

static inline bool active_bit(uint32_t active, XboxTarget t) {
    return (active & (1u << t)) != 0u;
}

static void gyro_to_stick(float &ox, float &oy) {
    GyroConfig gc;
    float ema[3], bias[3];
    bool init;
    int8_t ddir[2];
    portENTER_CRITICAL(&g_map_mux);
    gc = g_gyro;
    init = g_bias_init;
    ddir[0] = g_dial_dir[0];
    ddir[1] = g_dial_dir[1];
    for (int i = 0; i < 3; ++i) {
        ema[i] = g_ema[i];
        bias[i] = g_bias[i];
    }
    portEXIT_CRITICAL(&g_map_mux);

    if (gc.enabled == 0) {
        ox = 0.0f;
        oy = 0.0f;
        return;
    }
    if (gc.enabled == 1) {
        uint16_t pct = (gc.scale >= 15u && gc.scale <= 100u) ? gc.scale : 75u;
        float amp = (float)pct / 100.0f;
        ox = (float)ddir[0] * amp;
        oy = (float)ddir[1] * amp;
        return;
    }
    // gc.enabled == 2: gyroscope mode
    if (!init) {
        ox = 0.0f;
        oy = 0.0f;
        return;
    }
    float dx = (ema[gc.x_axis] - bias[gc.x_axis]) * (float)gc.x_sign;
    float dy = (ema[gc.y_axis] - bias[gc.y_axis]) * (float)gc.y_sign;
    float mag = sqrtf(dx * dx + dy * dy);
    float dz = (gc.scale <= 100u && gc.deadzone >= 30u) ? 20.0f : (float)gc.deadzone;
    if (mag <= dz || mag < 1e-4f) {
        ox = 0.0f;
        oy = 0.0f;
        return;
    }
    float sc = (gc.scale <= 100u) ? 4000.0f : (float)gc.scale;
    float norm = (mag - dz) / sc;
    if (norm > 1.0f) norm = 1.0f;
    float k = norm / mag;
    ox = dx * k;
    oy = dy * k;
}

static inline int16_t clamp16(float v) {
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)lrintf(v);
}

static inline int8_t clamp8(float v) {
    if (v > 127.0f) return 127;
    if (v < -127.0f) return -127;
    return (int8_t)lrintf(v);
}

void keymap_to_xinput(uint32_t active, int16_t gx, int16_t gy, int16_t gz, XInputReport &out) {
    (void)gx; (void)gy; (void)gz;
    memset(&out, 0, sizeof(out));
    out.report_id = 0x00;
    out.report_size = sizeof(XInputReport);

    uint8_t b0 = 0;
    if (active_bit(active, XT_DPAD_UP))    b0 |= XI_BTN0_DPAD_UP;
    if (active_bit(active, XT_DPAD_DOWN))  b0 |= XI_BTN0_DPAD_DOWN;
    if (active_bit(active, XT_DPAD_LEFT))  b0 |= XI_BTN0_DPAD_LEFT;
    if (active_bit(active, XT_DPAD_RIGHT)) b0 |= XI_BTN0_DPAD_RIGHT;
    if (active_bit(active, XT_MENU))       b0 |= XI_BTN0_START;
    if (active_bit(active, XT_VIEW))       b0 |= XI_BTN0_BACK;
    if (active_bit(active, XT_L3))         b0 |= XI_BTN0_L3;
    if (active_bit(active, XT_R3))         b0 |= XI_BTN0_R3;

    uint8_t b1 = 0;
    if (active_bit(active, XT_LB))         b1 |= XI_BTN1_LB;
    if (active_bit(active, XT_RB))         b1 |= XI_BTN1_RB;
    if (active_bit(active, XT_GUIDE))      b1 |= XI_BTN1_GUIDE;
    if (active_bit(active, XT_A))          b1 |= XI_BTN1_A;
    if (active_bit(active, XT_B))          b1 |= XI_BTN1_B;
    if (active_bit(active, XT_X))          b1 |= XI_BTN1_X;
    if (active_bit(active, XT_Y))          b1 |= XI_BTN1_Y;

    float gox = 0.0f, goy = 0.0f;
    bool clutch = active_bit(active, XT_GYRO_ZERO);
    if (!clutch) gyro_to_stick(gox, goy);

    bool rs_dx = active_bit(active, XT_RS_LEFT) || active_bit(active, XT_RS_RIGHT);
    bool rs_dy = active_bit(active, XT_RS_DOWN) || active_bit(active, XT_RS_UP);

    out.buttons0 = b0;
    out.buttons1 = b1;
    out.lt = active_bit(active, XT_LT) ? 255 : 0;
    out.rt = active_bit(active, XT_RT) ? 255 : 0;
    out.lx = axis16(active_bit(active, XT_LS_LEFT), active_bit(active, XT_LS_RIGHT));
    out.ly = axis16(active_bit(active, XT_LS_DOWN), active_bit(active, XT_LS_UP));
    out.rx = rs_dx ? axis16(active_bit(active, XT_RS_LEFT), active_bit(active, XT_RS_RIGHT))
                   : clamp16(gox * 32767.0f);
    out.ry = rs_dy ? axis16(active_bit(active, XT_RS_DOWN), active_bit(active, XT_RS_UP))
                   : clamp16(goy * 32767.0f);
}

void keymap_to_hid(uint32_t active, int16_t gx, int16_t gy, int16_t gz, HidState &out) {
    (void)gx; (void)gy; (void)gz;
    // W3C standard layout: 12=Up, 13=Down, 14=Left, 15=Right, 16=Home/Guide.
    uint32_t b = 0;
    if (active_bit(active, XT_A))          b |= 1u << 0;
    if (active_bit(active, XT_B))          b |= 1u << 1;
    if (active_bit(active, XT_X))          b |= 1u << 2;
    if (active_bit(active, XT_Y))          b |= 1u << 3;
    if (active_bit(active, XT_LB))         b |= 1u << 4;
    if (active_bit(active, XT_RB))         b |= 1u << 5;
    if (active_bit(active, XT_LT))         b |= 1u << 6;
    if (active_bit(active, XT_RT))         b |= 1u << 7;
    if (active_bit(active, XT_VIEW))       b |= 1u << 8;
    if (active_bit(active, XT_MENU))       b |= 1u << 9;
    if (active_bit(active, XT_L3))         b |= 1u << 10;
    if (active_bit(active, XT_R3))         b |= 1u << 11;
    if (active_bit(active, XT_DPAD_UP))    b |= 1u << 12;
    if (active_bit(active, XT_DPAD_DOWN))  b |= 1u << 13;
    if (active_bit(active, XT_DPAD_LEFT))  b |= 1u << 14;
    if (active_bit(active, XT_DPAD_RIGHT)) b |= 1u << 15;
    if (active_bit(active, XT_GUIDE))      b |= 1u << 16;

    bool u = active_bit(active, XT_DPAD_UP);
    bool d = active_bit(active, XT_DPAD_DOWN);
    bool l = active_bit(active, XT_DPAD_LEFT);
    bool r = active_bit(active, XT_DPAD_RIGHT);
    uint8_t hat = HAT_CENTER;
    if (u && r) hat = HAT_UP_RIGHT;
    else if (d && r) hat = HAT_DOWN_RIGHT;
    else if (d && l) hat = HAT_DOWN_LEFT;
    else if (u && l) hat = HAT_UP_LEFT;
    else if (u) hat = HAT_UP;
    else if (d) hat = HAT_DOWN;
    else if (l) hat = HAT_LEFT;
    else if (r) hat = HAT_RIGHT;

    float gox = 0.0f, goy = 0.0f;
    bool clutch = active_bit(active, XT_GYRO_ZERO);
    if (!clutch) gyro_to_stick(gox, goy);

    bool rs_dx = active_bit(active, XT_RS_LEFT) || active_bit(active, XT_RS_RIGHT);
    bool rs_dy = active_bit(active, XT_RS_DOWN) || active_bit(active, XT_RS_UP);

    out.buttons = b;
    out.hat = hat;
    out.lx = axis8(active_bit(active, XT_LS_LEFT), active_bit(active, XT_LS_RIGHT));
    out.ly = axis8(active_bit(active, XT_LS_DOWN), active_bit(active, XT_LS_UP));
    out.rx = rs_dx ? axis8(active_bit(active, XT_RS_LEFT), active_bit(active, XT_RS_RIGHT))
                   : clamp8(gox * 127.0f);
    out.ry = rs_dy ? axis8(active_bit(active, XT_RS_DOWN), active_bit(active, XT_RS_UP))
                   : clamp8(goy * 127.0f);
    out.lt = active_bit(active, XT_LT) ? 127 : 0;
    out.rt = active_bit(active, XT_RT) ? 127 : 0;
}
