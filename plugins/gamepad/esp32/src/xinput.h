#pragma once

#include <stdint.h>
#include <stdbool.h>

// Standard wired Xbox 360 (XInput) 20-byte input report.
struct __attribute__((packed)) XInputReport {
    uint8_t report_id;    // 0x00
    uint8_t report_size;  // 0x14 (20)
    uint8_t buttons0;     // bit0=UP, 1=DOWN, 2=LEFT, 3=RIGHT, 4=START, 5=BACK, 6=L3, 7=R3
    uint8_t buttons1;     // bit0=LB, 1=RB, 2=GUIDE, 3=0, 4=A, 5=B, 6=X, 7=Y
    uint8_t lt;           // 0..255
    uint8_t rt;           // 0..255
    int16_t lx;           // -32768..32767 (LEFT negative, RIGHT positive)
    int16_t ly;           // -32768..32767 (DOWN negative, UP positive)
    int16_t rx;           // -32768..32767
    int16_t ry;           // -32768..32767
    uint8_t reserved[6];
};

static_assert(sizeof(XInputReport) == 20, "XInputReport must be 20 bytes");

// Button0 bits
static constexpr uint8_t XI_BTN0_DPAD_UP    = 1u << 0;
static constexpr uint8_t XI_BTN0_DPAD_DOWN  = 1u << 1;
static constexpr uint8_t XI_BTN0_DPAD_LEFT  = 1u << 2;
static constexpr uint8_t XI_BTN0_DPAD_RIGHT = 1u << 3;
static constexpr uint8_t XI_BTN0_START      = 1u << 4;  // Menu
static constexpr uint8_t XI_BTN0_BACK       = 1u << 5;  // View
static constexpr uint8_t XI_BTN0_L3         = 1u << 6;
static constexpr uint8_t XI_BTN0_R3         = 1u << 7;

// Button1 bits
static constexpr uint8_t XI_BTN1_LB         = 1u << 0;
static constexpr uint8_t XI_BTN1_RB         = 1u << 1;
static constexpr uint8_t XI_BTN1_GUIDE      = 1u << 2;
static constexpr uint8_t XI_BTN1_A          = 1u << 4;
static constexpr uint8_t XI_BTN1_B          = 1u << 5;
static constexpr uint8_t XI_BTN1_X          = 1u << 6;
static constexpr uint8_t XI_BTN1_Y          = 1u << 7;

// Register the XInput vendor interface with TinyUSB. Must be called BEFORE USB.begin().
bool xinput_begin(void);

// Thread-safe report staging (safe to call from the BLE callback task).
void xinput_update(const XInputReport &rep);

struct XInputStats {
    uint32_t in_ok;
    uint32_t in_err;
    uint32_t out_cnt;
    uint32_t ctrl_cnt;
    uint16_t last_ctrl;
};

// Transmit pending report if USB is ready and IN endpoint is idle. Call from loop().
void xinput_task(void);

// Snapshot diagnostic counters.
void xinput_get_stats(XInputStats &out);
