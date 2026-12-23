#include "xinput.h"

#include <cstring>
#include <atomic>
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "esp32-hal-tinyusb.h"
#include "tusb.h"
#include "device/usbd_pvt.h"

static constexpr uint8_t XINPUT_DESC_LEN = 40;
static constexpr uint8_t XINPUT_SUBCLASS = 0x5D;
static constexpr uint8_t XINPUT_PROTOCOL = 0x01;
static constexpr uint8_t XINPUT_EP_SIZE  = 32;

static portMUX_TYPE g_xinput_mux = portMUX_INITIALIZER_UNLOCKED;
static XInputReport g_pending_rep = {0x00, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, {0}};
static XInputReport g_ctrl_rep    = {0x00, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, {0}};
alignas(4) static uint8_t g_tx_buf[20];
alignas(4) static uint8_t g_rx_buf[XINPUT_EP_SIZE];
static bool g_dirty = true;
static std::atomic<uint32_t> g_in_ok{0}, g_in_err{0}, g_out_cnt{0}, g_ctrl_cnt{0};
static std::atomic<uint16_t> g_last_ctrl{0};

static volatile uint8_t g_ep_in = 0;
static volatile uint8_t g_ep_out = 0;
static uint8_t g_itf_num = 0;
static bool g_registered = false;

static uint16_t xinput_load_descriptor(uint8_t *dst, uint8_t *itf) {
    uint8_t in_num = tinyusb_get_free_in_endpoint();
    uint8_t out_num = tinyusb_get_free_out_endpoint();
    if (!in_num || !out_num) {
        return 0;
    }
    uint8_t ep_in = (uint8_t)(in_num | 0x80u);
    uint8_t ep_out = out_num;
    uint8_t itf_num = *itf;
    *itf = (uint8_t)(itf_num + 1);

    const uint8_t desc[XINPUT_DESC_LEN] = {
        // Interface Descriptor (9 bytes)
        0x09, TUSB_DESC_INTERFACE, itf_num, 0x00, 0x02,
        0xFF, XINPUT_SUBCLASS, XINPUT_PROTOCOL, 0x00,

        // XInput Vendor Descriptor (17 bytes, type 0x21)
        0x11, 0x21, 0x10, 0x01, 0x01, 0x25, ep_in, 0x14,
        0x03, 0x03, 0x03, 0x04, 0x13, ep_out, 0x08, 0x03, 0x03,

        // Endpoint IN Descriptor (7 bytes): Interrupt IN, 32B, 4ms interval
        0x07, TUSB_DESC_ENDPOINT, ep_in, TUSB_XFER_INTERRUPT,
        XINPUT_EP_SIZE, 0x00, 0x04,

        // Endpoint OUT Descriptor (7 bytes): Interrupt OUT, 32B, 8ms interval
        0x07, TUSB_DESC_ENDPOINT, ep_out, TUSB_XFER_INTERRUPT,
        XINPUT_EP_SIZE, 0x00, 0x08,
    };

    memcpy(dst, desc, sizeof(desc));
    return sizeof(desc);
}

static void xinput_arm_out(uint8_t rhport) {
    uint8_t ep_out = g_ep_out;
    if (ep_out != 0 && !usbd_edpt_busy(rhport, ep_out) && usbd_edpt_claim(rhport, ep_out)) {
        if (!usbd_edpt_xfer(rhport, ep_out, g_rx_buf, sizeof(g_rx_buf))) {
            usbd_edpt_release(rhport, ep_out);
        }
    }
}

static void xinput_drv_init(void) {
}

static void xinput_drv_reset(uint8_t rhport) {
    (void)rhport;
    g_ep_in = 0;
    g_ep_out = 0;
    g_itf_num = 0;
    portENTER_CRITICAL(&g_xinput_mux);
    g_dirty = true;
    portEXIT_CRITICAL(&g_xinput_mux);
}

static uint16_t xinput_drv_open(uint8_t rhport, tusb_desc_interface_t const *desc_intf, uint16_t max_len) {
    if (!g_registered) return 0;
    if (desc_intf->bInterfaceClass != 0xFF ||
        desc_intf->bInterfaceSubClass != XINPUT_SUBCLASS ||
        desc_intf->bInterfaceProtocol != XINPUT_PROTOCOL) {
        return 0;
    }

    uint16_t drv_len = desc_intf->bLength;
    uint8_t const *p_desc = tu_desc_next(desc_intf);
    if (drv_len + 17 > max_len || tu_desc_type(p_desc) != 0x21) {
        return 0;
    }

    // Advance past the 17-byte XInput vendor descriptor.
    uint8_t vlen = tu_desc_len(p_desc);
    drv_len = (uint16_t)(drv_len + vlen);
    p_desc = tu_desc_next(p_desc);

    uint8_t ep_in = 0;
    uint8_t ep_out = 0;
    for (uint8_t i = 0; i < desc_intf->bNumEndpoints; ++i) {
        if (drv_len >= max_len || tu_desc_type(p_desc) != TUSB_DESC_ENDPOINT) {
            return 0;
        }
        tusb_desc_endpoint_t const *ep_desc = (tusb_desc_endpoint_t const *)p_desc;
        if (!usbd_edpt_open(rhport, ep_desc)) {
            return 0;
        }
        if (tu_edpt_dir(ep_desc->bEndpointAddress) == TUSB_DIR_IN) {
            ep_in = ep_desc->bEndpointAddress;
        } else {
            ep_out = ep_desc->bEndpointAddress;
        }
        drv_len = (uint16_t)(drv_len + ep_desc->bLength);
        p_desc = tu_desc_next(p_desc);
    }

    g_itf_num = desc_intf->bInterfaceNumber;
    g_ep_in = ep_in;
    g_ep_out = ep_out;

    if (ep_out != 0) {
        xinput_arm_out(rhport);
    }
    portENTER_CRITICAL(&g_xinput_mux);
    g_dirty = true;
    portEXIT_CRITICAL(&g_xinput_mux);

    return drv_len;
}

static bool xinput_drv_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) {
    if (stage == CONTROL_STAGE_SETUP) {
        g_ctrl_cnt.fetch_add(1, std::memory_order_relaxed);
        g_last_ctrl.store((uint16_t)(((uint16_t)request->bmRequestType << 8) | request->bRequest), std::memory_order_relaxed);
    }
    if (request->bmRequestType_bit.type == TUSB_REQ_TYPE_CLASS &&
        request->bmRequestType_bit.recipient == TUSB_REQ_RCPT_INTERFACE &&
        request->wIndex == g_itf_num &&
        request->bRequest == 0x01 /* GET_REPORT */) {
        if (stage == CONTROL_STAGE_SETUP) {
            portENTER_CRITICAL(&g_xinput_mux);
            g_ctrl_rep = g_pending_rep;
            portEXIT_CRITICAL(&g_xinput_mux);
            uint16_t len = request->wLength < sizeof(g_ctrl_rep) ? request->wLength : sizeof(g_ctrl_rep);
            return tud_control_xfer(rhport, request, &g_ctrl_rep, len);
        }
        return true;
    }
    return false;
}

static bool xinput_drv_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t result, uint32_t xferred_bytes) {
    (void)result;
    (void)xferred_bytes;

    if (ep_addr == g_ep_out) {
        g_out_cnt.fetch_add(1, std::memory_order_relaxed);
        // Re-arm OUT endpoint to absorb LED / rumble packets from host.
        xinput_arm_out(rhport);
        return true;
    }
    // IN endpoint submissions are owned solely by xinput_task() in loop()
    // to avoid cross-task races with the USB device task.
    return true;
}

static const usbd_class_driver_t g_xinput_driver = {
#if CFG_TUSB_DEBUG >= CFG_TUD_LOG_LEVEL
    .name = "XINPUT",
#endif
    .init = xinput_drv_init,
    .reset = xinput_drv_reset,
    .open = xinput_drv_open,
    .control_xfer_cb = xinput_drv_control_xfer_cb,
    .xfer_cb = xinput_drv_xfer_cb,
    .sof = nullptr,
};

extern "C" usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count) {
    if (!g_registered) {
        *driver_count = 0;
        return nullptr;
    }
    *driver_count = 1;
    return &g_xinput_driver;
}

bool xinput_begin(void) {
    if (g_registered) return true;
    g_registered = true;
    if (tinyusb_enable_interface(USB_INTERFACE_VENDOR, XINPUT_DESC_LEN, xinput_load_descriptor) != ESP_OK) {
        g_registered = false;
        return false;
    }
    return true;
}

void xinput_update(const XInputReport &rep) {
    portENTER_CRITICAL(&g_xinput_mux);
    g_pending_rep = rep;
    g_pending_rep.report_id = 0x00;
    g_pending_rep.report_size = sizeof(XInputReport);
    g_dirty = true;
    portEXIT_CRITICAL(&g_xinput_mux);
}

void xinput_task(void) {
    uint8_t ep_in = g_ep_in;
    if (!g_registered || ep_in == 0 || !tud_ready()) return;
    if (usbd_edpt_busy(0, ep_in)) return;

    bool have = false;
    portENTER_CRITICAL(&g_xinput_mux);
    have = g_dirty;
    portEXIT_CRITICAL(&g_xinput_mux);
    if (!have) return;

    if (!usbd_edpt_claim(0, ep_in)) return;

    portENTER_CRITICAL(&g_xinput_mux);
    if (!g_dirty) {
        portEXIT_CRITICAL(&g_xinput_mux);
        usbd_edpt_release(0, ep_in);
        return;
    }
    memcpy(g_tx_buf, &g_pending_rep, sizeof(g_tx_buf));
    g_dirty = false;
    portEXIT_CRITICAL(&g_xinput_mux);

    if (!usbd_edpt_xfer(0, ep_in, g_tx_buf, sizeof(g_tx_buf))) {
        g_in_err.fetch_add(1, std::memory_order_relaxed);
        portENTER_CRITICAL(&g_xinput_mux);
        g_dirty = true;
        portEXIT_CRITICAL(&g_xinput_mux);
        usbd_edpt_release(0, ep_in);
    } else {
        g_in_ok.fetch_add(1, std::memory_order_relaxed);
    }
}

void xinput_get_stats(XInputStats &out) {
    out.in_ok = g_in_ok.load(std::memory_order_relaxed);
    out.in_err = g_in_err.load(std::memory_order_relaxed);
    out.out_cnt = g_out_cnt.load(std::memory_order_relaxed);
    out.ctrl_cnt = g_ctrl_cnt.load(std::memory_order_relaxed);
    out.last_ctrl = g_last_ctrl.load(std::memory_order_relaxed);
}
