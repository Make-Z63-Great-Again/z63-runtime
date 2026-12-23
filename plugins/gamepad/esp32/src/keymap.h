#pragma once

#include <stdint.h>
#include <stddef.h>
#include "xinput.h"

// Camera SW0 resident power/main bit — must never be treated as a pressed button.
static constexpr uint32_t SW0_MAIN_BIT   = 0x00000200u;
static constexpr uint32_t SW1_DELETE_BIT = 0x00004000u;

enum XboxTarget : uint8_t {
    XT_A = 0,
    XT_B = 1,
    XT_X = 2,
    XT_Y = 3,
    XT_LB = 4,
    XT_RB = 5,
    XT_LT = 6,
    XT_RT = 7,
    XT_VIEW = 8,
    XT_MENU = 9,
    XT_L3 = 10,
    XT_R3 = 11,
    XT_GUIDE = 12,
    XT_DPAD_UP = 13,
    XT_DPAD_DOWN = 14,
    XT_DPAD_LEFT = 15,
    XT_DPAD_RIGHT = 16,
    XT_LS_UP = 17,
    XT_LS_DOWN = 18,
    XT_LS_LEFT = 19,
    XT_LS_RIGHT = 20,
    XT_RS_UP = 21,
    XT_RS_DOWN = 22,
    XT_RS_LEFT = 23,
    XT_RS_RIGHT = 24,
    XT_GYRO_ZERO = 25,
    XT_COUNT = 26
};

static constexpr size_t MAX_BINDINGS = 48;

struct Binding {
    uint8_t target;  // XboxTarget (0..24)
    uint8_t bank;    // 0=SW0, 1=SW1, 2=SW2
    uint32_t mask;   // Any bit set in this mask activates target
};

struct HidState {
    uint32_t buttons;
    int8_t lx, ly, rx, ry;
    int8_t lt, rt;
    uint8_t hat;
};

enum UsbMode : uint8_t {
    USB_MODE_XINPUT = 0,
    USB_MODE_HID    = 1,
};

struct GyroConfig {
    uint8_t enabled;   // 0=off, 1=command dials, 2=gyroscope
    uint8_t x_axis;    // 0=GX, 1=GY, 2=GZ (gyro mode)
    uint8_t y_axis;    // 0=GX, 1=GY, 2=GZ (gyro mode)
    int8_t x_sign;     // +1 or -1
    int8_t y_sign;     // +1 or -1
    uint16_t deadzone; // dials: pulse ms per click; gyro: radial deadzone LSB
    uint16_t scale;    // dials: stick strength %; gyro: full-deflection LSB
};

// Load usb_mode and bindings from NVS (falling back to defaults if empty).
void keymap_init(void);

uint8_t keymap_get_usb_mode(void);
bool keymap_set_usb_mode(uint8_t mode);

void keymap_get_gyro(GyroConfig &out);
bool keymap_set_gyro(const GyroConfig &cfg);
void keymap_gyro_feed(int16_t gx, int16_t gy, int16_t gz, uint32_t now_ms);
void keymap_gyro_zero(int16_t gx, int16_t gy, int16_t gz);
void keymap_dial_feed(int8_t main_cnt, int8_t sub_cnt, uint32_t now_ms);
bool keymap_dial_tick(uint32_t now_ms);

// Thread-safe snapshot copy of active bindings.
size_t keymap_copy_bindings(Binding *out, size_t max_out);

// Mutating operations persist to NVS immediately.
bool keymap_set_target(uint8_t target, uint8_t bank, uint32_t mask);
bool keymap_add_target(uint8_t target, uint8_t bank, uint32_t mask);
bool keymap_clear_target(uint8_t target);
void keymap_reset_defaults(void);

// Evaluate raw camera switch masks into a bitmask of active XboxTarget bits.
uint32_t keymap_eval_targets(uint32_t s0, uint32_t s1, uint32_t s2);

void keymap_to_xinput(uint32_t active, int16_t gx, int16_t gy, int16_t gz, XInputReport &out);
void keymap_to_hid(uint32_t active, int16_t gx, int16_t gy, int16_t gz, HidState &out);
