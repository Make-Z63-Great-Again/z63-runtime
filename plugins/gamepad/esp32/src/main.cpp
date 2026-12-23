// Z6III BLE switch advertisement -> USB Xbox 360 (XInput) / HID gamepad bridge.
// BLE adv: company 0xffff, payload "Z6P" ver=1 seq:u16 sw0:u32 sw1:u32 sw2:u32.
// Configurable key mapping stored in NVS, controlled over USB CDC serial.

#include <Arduino.h>
#include <esp_system.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <USB.h>
#include <USBCDC.h>
#include <USBHIDGamepad.h>

#include "xinput.h"
#include "keymap.h"

// Explicit USBCDC instance so we can configure USB.VID/PID and register the
// XInput vendor interface BEFORE USB.begin() runs (with CDC_ON_BOOT=0,
// app_main() does not auto-start TinyUSB before setup()).
static USBCDC USBSerial(0);
static USBHIDGamepad *g_gamepad = nullptr;
static uint8_t g_usb_mode = USB_MODE_XINPUT;
static bool g_scan_started = false;

static std::atomic<uint32_t> g_seen{0}, g_z6p{0}, g_applied{0};
static volatile uint32_t g_event_log = 0;

struct EvRecord { uint32_t seq, m0, m1, m2, ms; int16_t gx, gy, gz; int8_t d0, d1; uint8_t ver; };
#define EVQ_SIZE 64u
static EvRecord g_evq[EVQ_SIZE];
static std::atomic<uint32_t> g_ev_head{0}, g_ev_tail{0}, g_ev_dropped{0};

static void evq_push(uint32_t seq, uint32_t m0, uint32_t m1, uint32_t m2,
                     int16_t gx, int16_t gy, int16_t gz,
                     int8_t d0, int8_t d1, uint8_t ver) {
    if (!g_event_log) return;
    uint32_t h = g_ev_head.load(std::memory_order_relaxed);
    uint32_t t = g_ev_tail.load(std::memory_order_acquire);
    if (h - t >= EVQ_SIZE) {
        g_ev_dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    g_evq[h % EVQ_SIZE] = EvRecord{seq, m0, m1, m2, (uint32_t)millis(), gx, gy, gz, d0, d1, ver};
    g_ev_head.store(h + 1, std::memory_order_release);
}

static uint32_t g_last_seq = 0;
static bool g_have_seq = false;

// Remember last raw camera masks + gyro so changing a binding/gyro config re-applies immediately.
static std::atomic<uint32_t> g_cur_s0{0}, g_cur_s1{0}, g_cur_s2{0};
static std::atomic<int16_t> g_cur_gx{0}, g_cur_gy{0}, g_cur_gz{0};
static bool g_prev_valid = false;
static bool g_prev_zero_held = false;
static XInputReport g_prev_xi;
static HidState g_prev_hid;

static void apply_masks(uint32_t s0, uint32_t s1, uint32_t s2,
                        int16_t gx, int16_t gy, int16_t gz) {
    uint32_t active = keymap_eval_targets(s0, s1, s2);
    bool zero_held = (active & (1u << XT_GYRO_ZERO)) != 0u;
    if (zero_held && !g_prev_zero_held) {
        keymap_gyro_zero(gx, gy, gz);
    }
    g_prev_zero_held = zero_held;

    if (g_usb_mode == USB_MODE_XINPUT) {
        XInputReport rep;
        keymap_to_xinput(active, gx, gy, gz, rep);
        if (g_prev_valid && memcmp(&rep, &g_prev_xi, sizeof(rep)) == 0) return;
        g_prev_xi = rep;
        g_prev_valid = true;
        xinput_update(rep);
    } else if (g_gamepad != nullptr) {
        HidState st;
        keymap_to_hid(active, gx, gy, gz, st);
        if (g_prev_valid && memcmp(&st, &g_prev_hid, sizeof(st)) == 0) return;
        g_prev_hid = st;
        g_prev_valid = true;
        g_gamepad->send(st.lx, st.ly, st.rx, st.ry, st.lt, st.rt, st.hat, st.buttons);
    }
}

class SwitchScanCallbacks : public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice device) override {
        g_seen.fetch_add(1, std::memory_order_relaxed);
        if (!device.haveManufacturerData()) return;
        std::string md = device.getManufacturerData();
        const uint8_t *p = reinterpret_cast<const uint8_t *>(md.data());
        size_t n = md.size();
        size_t off = 0;
        // Arduino's BLEAdvertisedDevice usually includes the 2-byte company ID.
        if (n >= 20 && p[0] == 0xff && p[1] == 0xff) off = 2;
        else if (n >= 18 && p[0] == 'Z' && p[1] == '6' && p[2] == 'P') off = 0;
        else return;
        if (n < off + 18 || p[off] != 'Z' || p[off+1] != '6' || p[off+2] != 'P') return;
        uint8_t ver = p[off+3];
        if (ver < 1 || ver > 4) return;
        if (ver >= 2 && n < off + 24) return;
        uint16_t seq = (uint16_t)p[off+4] | ((uint16_t)p[off+5] << 8);
        uint32_t m0 = (uint32_t)p[off+6] | ((uint32_t)p[off+7]<<8) |
                      ((uint32_t)p[off+8]<<16) | ((uint32_t)p[off+9]<<24);
        uint32_t m1 = (uint32_t)p[off+10] | ((uint32_t)p[off+11]<<8) |
                      ((uint32_t)p[off+12]<<16) | ((uint32_t)p[off+13]<<24);
        uint32_t m2 = (uint32_t)p[off+14] | ((uint32_t)p[off+15]<<8) |
                      ((uint32_t)p[off+16]<<16) | ((uint32_t)p[off+17]<<24);
        int16_t gx = 0, gy = 0, gz = 0;
        int8_t d0 = 0, d1 = 0;
        if (ver == 4) {
            d0 = (int8_t)p[off+18];
            d1 = (int8_t)p[off+19];
            gx = (int16_t)((uint16_t)p[off+20] | ((uint16_t)p[off+21] << 8));
            gy = (int16_t)((uint16_t)p[off+22] | ((uint16_t)p[off+23] << 8));
        } else if (ver == 2 || ver == 3) {
            gx = (int16_t)((uint16_t)p[off+18] | ((uint16_t)p[off+19] << 8));
            gy = (int16_t)((uint16_t)p[off+20] | ((uint16_t)p[off+21] << 8));
            gz = (int16_t)((uint16_t)p[off+22] | ((uint16_t)p[off+23] << 8));
            if (ver == 3) { d0 = (int8_t)gx; d1 = (int8_t)gy; }
        }
        g_z6p.fetch_add(1, std::memory_order_relaxed);
        if (g_have_seq && seq == g_last_seq) return;
        g_have_seq = true;
        g_last_seq = seq;
        g_applied.fetch_add(1, std::memory_order_relaxed);

        uint32_t prev_m0 = g_cur_s0.exchange(m0, std::memory_order_relaxed);
        uint32_t prev_m1 = g_cur_s1.exchange(m1, std::memory_order_relaxed);
        uint32_t prev_m2 = g_cur_s2.exchange(m2, std::memory_order_relaxed);
        g_cur_gx.store(gx, std::memory_order_relaxed);
        g_cur_gy.store(gy, std::memory_order_relaxed);
        g_cur_gz.store(gz, std::memory_order_relaxed);

        static int8_t s_ev_d0 = 0, s_ev_d1 = 0;
        static uint32_t s_ev_gyro_ms = 0;
        bool btn_or_dial_changed = (m0 != prev_m0) || (m1 != prev_m1) || (m2 != prev_m2) ||
                                   (d0 != s_ev_d0) || (d1 != s_ev_d1);
        s_ev_d0 = d0;
        s_ev_d1 = d1;

        uint32_t now_ms = (uint32_t)millis();
        if (ver == 4) {
            keymap_dial_feed(d0, d1, now_ms);
            keymap_gyro_feed(gx, gy, 0, now_ms);
        } else if (ver == 3) {
            keymap_dial_feed(d0, d1, now_ms);
        } else if (ver == 2) {
            keymap_gyro_feed(gx, gy, gz, now_ms);
        }

        // Stage XInput report (or send HID report) immediately.
        apply_masks(m0, m1, m2, gx, gy, gz);
        // Throttle pure gyro-only EV serial lines to <=10Hz to lighten CDC traffic
        // while keeping button/dial events immediate.
        if (btn_or_dial_changed || (uint32_t)(now_ms - s_ev_gyro_ms) >= 100u) {
            s_ev_gyro_ms = now_ms;
            evq_push(seq, m0, m1, m2, gx, gy, gz, d0, d1, ver);
        }
    }
};

static void set_log_enabled(bool en) {
    if (en) {
        g_ev_head.store(0, std::memory_order_relaxed);
        g_ev_tail.store(0, std::memory_order_relaxed);
        g_ev_dropped.store(0, std::memory_order_relaxed);
        g_event_log = 1;
    } else {
        g_event_log = 0;
        g_ev_head.store(0, std::memory_order_relaxed);
        g_ev_tail.store(0, std::memory_order_relaxed);
    }
}

static void reapply_current(void) {
    g_prev_valid = false;
    apply_masks(g_cur_s0.load(std::memory_order_relaxed),
                g_cur_s1.load(std::memory_order_relaxed),
                g_cur_s2.load(std::memory_order_relaxed),
                g_cur_gx.load(std::memory_order_relaxed),
                g_cur_gy.load(std::memory_order_relaxed),
                g_cur_gz.load(std::memory_order_relaxed));
}

static void handle_command(char *line) {
    // Trim leading/trailing spaces
    while (*line == ' ' || *line == '\t') ++line;
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t')) {
        line[--len] = '\0';
    }
    if (len == 0) return;

    if (strcmp(line, "PING") == 0) {
        USBSerial.println("PONG");
        return;
    }
    if (strcmp(line, "1") == 0 || strcmp(line, "LOG 1") == 0) {
        set_log_enabled(true);
        return;
    }
    if (strcmp(line, "0") == 0 || strcmp(line, "LOG 0") == 0) {
        set_log_enabled(false);
        return;
    }
    if (strcmp(line, "GET") == 0) {
        USBSerial.printf("MODE %u\n", (unsigned)g_usb_mode);
        Binding copy[MAX_BINDINGS];
        size_t n = keymap_copy_bindings(copy, MAX_BINDINGS);
        for (size_t i = 0; i < n; ++i) {
            USBSerial.printf("BIND %u %u %08x\n",
                          (unsigned)copy[i].target,
                          (unsigned)copy[i].bank,
                          (unsigned)copy[i].mask);
        }
        GyroConfig gc;
        keymap_get_gyro(gc);
        USBSerial.printf("GYRO %u %u %u %d %d %u %u\n",
                         (unsigned)gc.enabled, (unsigned)gc.x_axis, (unsigned)gc.y_axis,
                         (int)gc.x_sign, (int)gc.y_sign,
                         (unsigned)gc.deadzone, (unsigned)gc.scale);
        USBSerial.println("END");
        return;
    }
    if (strncmp(line, "GYRO ", 5) == 0) {
        unsigned en = 0, xa = 0, ya = 0, dz = 0, sc = 0;
        int xs = 1, ys = 1;
        if (sscanf(line + 5, "%u %u %u %d %d %u %u", &en, &xa, &ya, &xs, &ys, &dz, &sc) == 7) {
            GyroConfig gc = {
                (uint8_t)en, (uint8_t)xa, (uint8_t)ya,
                (int8_t)xs, (int8_t)ys,
                (uint16_t)dz, (uint16_t)sc
            };
            if (keymap_set_gyro(gc)) {
                reapply_current();
                USBSerial.println("OK GYRO");
                return;
            }
        }
        USBSerial.println("ERR GYRO");
        return;
    }
    if (strncmp(line, "SET ", 4) == 0) {
        unsigned t = 0, bank = 0;
        uint32_t mask = 0;
        if (sscanf(line + 4, "%u %u %lx", &t, &bank, (unsigned long *)&mask) == 3 &&
            keymap_set_target((uint8_t)t, (uint8_t)bank, mask)) {
            reapply_current();
            USBSerial.println("OK SET");
        } else {
            USBSerial.println("ERR SET");
        }
        return;
    }
    if (strncmp(line, "ADD ", 4) == 0) {
        unsigned t = 0, bank = 0;
        uint32_t mask = 0;
        if (sscanf(line + 4, "%u %u %lx", &t, &bank, (unsigned long *)&mask) == 3 &&
            keymap_add_target((uint8_t)t, (uint8_t)bank, mask)) {
            reapply_current();
            USBSerial.println("OK ADD");
        } else {
            USBSerial.println("ERR ADD");
        }
        return;
    }
    if (strncmp(line, "CLR ", 4) == 0) {
        unsigned t = 0;
        if (sscanf(line + 4, "%u", &t) == 1 && keymap_clear_target((uint8_t)t)) {
            reapply_current();
            USBSerial.println("OK CLR");
        } else {
            USBSerial.println("ERR CLR");
        }
        return;
    }
    if (strcmp(line, "RESET") == 0) {
        keymap_reset_defaults();
        reapply_current();
        USBSerial.println("OK RESET");
        return;
    }
    if (strcmp(line, "ZERO") == 0) {
        keymap_gyro_zero(g_cur_gx.load(std::memory_order_relaxed),
                         g_cur_gy.load(std::memory_order_relaxed),
                         g_cur_gz.load(std::memory_order_relaxed));
        reapply_current();
        USBSerial.println("OK ZERO");
        return;
    }
    if (strncmp(line, "MODE ", 5) == 0) {
        unsigned m = 0;
        if (sscanf(line + 5, "%u", &m) == 1 && keymap_set_usb_mode((uint8_t)m)) {
            USBSerial.printf("OK MODE %u REBOOT\n", m);
            USBSerial.flush();
            delay(150);
            ESP.restart();
        } else {
            USBSerial.println("ERR MODE");
        }
        return;
    }
    USBSerial.println("ERR CMD");
}

static char g_cmd_buf[128];
static size_t g_cmd_len = 0;

static void poll_serial_commands(void) {
    while (USBSerial.available() > 0) {
        int c = USBSerial.read();
        if (c < 0) break;
        if (c == '\r' || c == '\n') {
            if (g_cmd_len > 0) {
                g_cmd_buf[g_cmd_len] = '\0';
                handle_command(g_cmd_buf);
                g_cmd_len = 0;
            }
        } else if (g_cmd_len < sizeof(g_cmd_buf) - 1) {
            g_cmd_buf[g_cmd_len++] = (char)c;
        } else {
            // Line too long: discard until newline
            g_cmd_len = 0;
        }
    }
}

void setup() {
    keymap_init();
    g_usb_mode = keymap_get_usb_mode();

    USBSerial.enableReboot(true);
    USBSerial.begin(115200);
    if (g_usb_mode == USB_MODE_XINPUT) {
        USB.VID(0x045E);
        USB.PID(0x028E);
        USB.productName("Controller");
        USB.manufacturerName("Microsoft");
        USB.firmwareVersion(0x0114);
        USB.usbVersion(0x0200);
        xinput_begin();
    } else {
        g_gamepad = new USBHIDGamepad();
        g_gamepad->begin();
    }
    USB.begin();
    delay(200);

    USBSerial.printf("[Z6P] Ready mode=%u (%s)\n", (unsigned)g_usb_mode,
                  g_usb_mode == USB_MODE_XINPUT ? "XInput" : "HID");

    BLEDevice::init("Z63-Gamepad");
    BLEScan *scan = BLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(new SwitchScanCallbacks(), true, true);
    scan->setActiveScan(false);   // adv data is in ADV_IND; do not wait for scan rsp
    scan->setInterval(20);
    scan->setWindow(20);
    g_scan_started = scan->start(0, nullptr, false);  // duration 0 = continuous
    USBSerial.printf("[Z6P] BLE scan start rc=%d\n", (int)g_scan_started);
}

void loop() {
    if (keymap_dial_tick((uint32_t)millis())) {
        reapply_current();
    }
    if (g_usb_mode == USB_MODE_XINPUT) {
        xinput_task();
    }

    poll_serial_commands();

    // Drain queued EV records only when the CDC TX buffer has room. The BLE
    // callback never blocks on Serial; bursts queue up here.
    for (;;) {
        uint32_t t = g_ev_tail.load(std::memory_order_relaxed);
        uint32_t h = g_ev_head.load(std::memory_order_acquire);
        if (t == h) break;
        EvRecord e = g_evq[t % EVQ_SIZE];
        char line[112];
        int n;
        if (e.ver == 4) {
            n = snprintf(line, sizeof(line), "EV %u %08x %08x %08x %u %d %d %d %d\n",
                         (unsigned)e.seq, (unsigned)e.m0, (unsigned)e.m1, (unsigned)e.m2,
                         (unsigned)e.ms, (int)e.gx, (int)e.gy, (int)e.d0, (int)e.d1);
        } else {
            n = snprintf(line, sizeof(line), "EV %u %08x %08x %08x %u %d %d %d\n",
                         (unsigned)e.seq, (unsigned)e.m0, (unsigned)e.m1, (unsigned)e.m2,
                         (unsigned)e.ms, (int)e.gx, (int)e.gy, (int)e.gz);
        }
        if (n <= 0 || n >= (int)sizeof(line) || USBSerial.availableForWrite() < n) break;
        USBSerial.write((const uint8_t *)line, (size_t)n);
        g_ev_tail.store(t + 1, std::memory_order_release);
    }

    // Once per second: raw adv reports seen, Z6P packets, distinct seqs applied.
    static uint32_t st_last = 0;
    uint32_t now = millis();
    if (g_event_log && now - st_last >= 1000u) {
        st_last = now;
        XInputStats xs = {0, 0, 0, 0, 0};
        if (g_usb_mode == USB_MODE_XINPUT) {
            xinput_get_stats(xs);
        }
        char line[160];
        int n = snprintf(line, sizeof(line),
                         "ST %u %u %u %u %u heap=%u rst=%d xi=%u/%u/%u/%u/%04x\n",
                         (unsigned)now,
                         (unsigned)g_seen.load(), (unsigned)g_z6p.load(),
                         (unsigned)g_applied.load(), (unsigned)g_ev_dropped.load(),
                         (unsigned)ESP.getFreeHeap(),
                         (int)esp_reset_reason(),
                         (unsigned)xs.in_ok, (unsigned)xs.in_err,
                         (unsigned)xs.out_cnt, (unsigned)xs.ctrl_cnt,
                         (unsigned)xs.last_ctrl);
        if (n > 0 && n < (int)sizeof(line) && USBSerial.availableForWrite() >= n) {
            USBSerial.write((const uint8_t *)line, (size_t)n);
        }
    }

    delay(1);
}
