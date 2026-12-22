/* C2.01 QEMU resident BLE receive adapter. Only report bytes cross from
 * BlueSDK to Port storage. The UI task owns registration, reading and polling.
 */
#define BLE_TAP_PC 0x4123ccfcULL
#define BLE_ORIGINAL 0x97fec17eu

extern void c201_ble_tap(void) __attribute__((visibility("hidden")));

static int ble_install(void)
{
    intptr_t tap_delta = (intptr_t)(uintptr_t)c201_ble_tap - (intptr_t)BLE_TAP_PC;
    uint32_t branch = 0x94000000u | ((uint32_t)(tap_delta / 4) & 0x03ffffffu);
    volatile uint32_t *alias = (volatile uint32_t *)(BLE_TAP_PC + DELTA);
    const volatile uint32_t *execute = (const volatile uint32_t *)BLE_TAP_PC;

    if ((tap_delta & 3) || tap_delta < -(1 << 27) || tap_delta >= (1 << 27))
        return 0;
    if (STATE->ble.installed)
        return *execute == branch && *alias == branch;
    if (*execute == branch && *alias == branch) {
        STATE->ble.installed = 1;
        return 1;
    }
    if (*execute != BLE_ORIGINAL || *alias != BLE_ORIGINAL)
        return 0;
    *alias = branch;
    __asm__ volatile("dc cvau, %0\n dsb ish\n ic ivau, %1\n dsb ish\n isb"
                     :: "r"(alias), "r"(execute) : "memory");
    STATE->ble.installed = 1;
    return 1;
}

/* Single exclusive attempt. A competing or reentrant report can be dropped.
 * Registration uses the same gate to retire a filter synchronously. */
static int ble_try_enter(void)
{
    uint32_t old, failed;
    uint32_t *gate = &STATE->ble.admission;
    __asm__ volatile("ldaxr %w0, [%2]\n"
                     "cbnz %w0, 1f\n"
                     "stxr %w1, %w3, [%2]\n"
                     "b 2f\n"
                     "1: clrex\n"
                     "mov %w1, #1\n"
                     "2:"
                     : "=&r"(old), "=&r"(failed) : "r"(gate), "r"(1u) : "memory");
    return failed == 0;
}

static void ble_leave(void)
{
    __atomic_store_n(&STATE->ble.admission, 0, __ATOMIC_RELEASE);
}

__attribute__((visibility("hidden"))) void c201_ble_capture(const uint8_t *p)
{
    uint8_t len = p[24];
    if (len > 31 || p[16] > 3 || !ble_try_enter())
        return;
    for (unsigned i = 0; i < C201_BLE_SESSIONS; ++i) {
        c201_ble_session_t *s = &STATE->ble.sessions[i];
        if (!s->handle)
            continue;
        if (!(s->filter.flags & Z63_BLE_FILTER_ANY) &&
            (s->filter.addr_type != p[16] || memcmp(s->filter.addr, p, 6)))
            continue;
        uint32_t head = s->head;
        if (head - __atomic_load_n(&s->tail, __ATOMIC_ACQUIRE) >= C201_BLE_DEPTH) {
            if (s->dropped != UINT32_MAX)
                ++s->dropped;
            continue;
        }
        z63_ble_report_t *report = &s->reports[head % C201_BLE_DEPTH];
        memset(report, 0, sizeof(*report));
        report->sequence = ++s->sequence;
        report->dropped = s->dropped;
        memcpy(report->addr, p, sizeof(report->addr));
        report->addr_type = p[16];
        report->event_type = p[15];
        report->rssi_dbm = (int8_t)p[56];
        report->ad_len = len;
        memcpy(report->ad, p + 25, len);
        __atomic_store_n(&s->head, head + 1, __ATOMIC_RELEASE);
    }
    ble_leave();
}

static c201_ble_session_t *ble_session(void *token)
{
    for (unsigned i = 0; i < C201_BLE_SESSIONS; ++i) {
        c201_ble_session_t *s = &STATE->ble.sessions[i];
        if (token == s && s->image_text)
            return s;
    }
    return NULL;
}

static z63_status_t ble_scan_register(void *token, const z63_ble_scan_filter_t *filter,
                                      z63_ble_handle_t *handle)
{
    c201_ble_session_t *s = ble_session(token);
    if (!s || !filter || !handle || filter->struct_size != sizeof(*filter) ||
        filter->addr_type > 3 || filter->reserved || (filter->flags & ~Z63_BLE_FILTER_ANY))
        return Z63_ERR_INVALID;
    if (!ble_install())
        return Z63_ERR_MISMATCH;
    if (s->handle || STATE->ble.generation == UINT32_MAX || !ble_try_enter())
        return Z63_ERR_BUSY;
    s->filter = *filter;
    s->head = s->tail = s->sequence = s->dropped = 0;
    *handle = s->handle = ++STATE->ble.generation;
    STATE->ble.scan_wanted = 1;
    ble_leave();
    return Z63_OK;
}

/* C2.01 stock EG bindings; audit_c201_parity.py checks the source image. */
#define GPS_QUEUE_PC 0x41035b70ULL
#define GPS_QUEUE_ID (*(const volatile uint32_t *)0xa0413f908ULL)
#define GPS_STATUS (*(const volatile uint32_t *)0xa035db140ULL)
#define GPS_SOURCE (*(const volatile uint32_t *)0xa0413f988ULL)
#define GPS_SOURCE_IDLE 1u
#define GPS_SOURCE_ACTIVE 10u
#define GPS_NATIVE_RECORD ((const void *)0xa0413f9a4ULL)
#define GPS_EVENT_FIX 0x0409000fu
#define GPS_EVENT_ENTER 0x0409000cu
#define GPS_EVENT_CLEAR 0x0409000du
#define GPS_EVENT_EXIT 0x0409000eu
#define GPS_LOC_QUEUE_PC 0x41154264ULL
#define GPS_LOC_GP1A_ACTIVE (*(const volatile uint8_t *)0xa04ce3e84ULL)
#define GPS_LOC_EVENT_STATUS 0x04020012u

static int gps_entries_match(void)
{
    return *(const volatile uint32_t *)GPS_QUEUE_PC == 0xf81c0ffeu &&
           *(const volatile uint32_t *)GPS_LOC_QUEUE_PC == 0xf81e0ffeu &&
           *(const volatile uint64_t *)0x441b9f00ULL == 0x41037754ULL &&
           *(const volatile uint64_t *)0x441b9ef0ULL == 0x41037674ULL &&
           *(const volatile uint64_t *)0x441b9ef8ULL == 0x410376a0ULL &&
           *(const volatile uint64_t *)0x441b9900ULL == 0x41036850ULL &&
           *(const volatile uint32_t *)0x41037754ULL == 0xd101c3ffu &&
           *(const volatile uint32_t *)0x41037674ULL == 0xd10083ffu &&
           *(const volatile uint32_t *)0x410376a0ULL == 0xd101c3ffu &&
           *(const volatile uint32_t *)0x41036850ULL == 0xd29f3108u;
}

static void gps_enqueue(uint32_t event, const void *record, uint32_t size)
{
    /* The native queue allocates and copies the record synchronously. Its
     * worker owns the application lock, state transition and notifications. */
    ((void (*)(uint32_t, const void *, uint32_t))GPS_QUEUE_PC)(event, record, size);
}

static void gps_request_withdrawal(z63_ble_handle_t handle)
{
    if (STATE->ble.gps_owner == handle && !STATE->ble.gps_withdraw_at)
        STATE->ble.gps_withdraw_at = 1;
}

static void gps_poll_withdrawal(uint64_t now)
{
    if (!STATE->ble.gps_withdraw_at || now < STATE->ble.gps_withdraw_at)
        return;
    if (!gps_entries_match() || !GPS_QUEUE_ID || GPS_SOURCE != GPS_SOURCE_ACTIVE ||
        (GPS_STATUS != 0 && (GPS_STATUS != 2 ||
         memcmp(GPS_NATIVE_RECORD, STATE->ble.gps_record, sizeof(STATE->ble.gps_record))))) {
        STATE->ble.gps_owner = 0;
        STATE->ble.gps_withdraw_at = 0;
        return;
    }
    /* Observe the native clear before returning the service to idle. The
     * queue entry is void and can drop a message if allocation fails. */
    gps_enqueue(GPS_STATUS == 2 ? GPS_EVENT_CLEAR : GPS_EVENT_EXIT, NULL, 0);
    STATE->ble.gps_withdraw_at = now + 100;
}

static void gps_coord(uint32_t *out, int32_t value)
{
    uint32_t magnitude = (uint32_t)(value < 0 ? -value : value);
    /* Native coordinates are degrees and decimal minutes with four
     * fractional digits. Round on the full angle so minutes carry. */
    uint32_t minutes = (uint32_t)(((uint64_t)magnitude * 6 + 50) / 100);
    uint32_t fraction = minutes % 10000;
    out[0] = value < 0;
    out[1] = (minutes / 600000) | ((minutes / 10000 % 60) << 8) |
             ((fraction / 100) << 16) | ((fraction % 100) << 24);
}

static z63_status_t ble_gps_publish(void *token, z63_ble_handle_t handle, const z63_gps_fix_t *fix)
{
    c201_ble_session_t *s = ble_session(token);
    if (!s || !handle || s->handle != handle || !s->published || !s->polling ||
        (s->filter.flags & Z63_BLE_FILTER_ANY))
        return Z63_ERR_DENIED;
    if (!gps_entries_match() || !GPS_QUEUE_ID) return Z63_ERR_UNSUPPORTED;
    if (!fix) {
        gps_request_withdrawal(handle);
        return Z63_OK;
    }
    if (fix->lat_e7 < -900000000 || fix->lat_e7 > 900000000 ||
        fix->lon_e7 < -1800000000 || fix->lon_e7 > 1800000000 ||
        fix->altitude_m < -1000 || fix->altitude_m > 10000 ||
        fix->utc < 946684800u || fix->utc <= STATE->ble.gps_utc)
        return Z63_ERR_INVALID;
    int entering = !STATE->ble.gps_owner && GPS_SOURCE == GPS_SOURCE_IDLE && GPS_STATUS == 0;
    int updating = STATE->ble.gps_owner == handle && GPS_SOURCE == GPS_SOURCE_ACTIVE &&
                   GPS_STATUS == 2 &&
                   !memcmp(GPS_NATIVE_RECORD, STATE->ble.gps_record, sizeof(STATE->ble.gps_record));
    if (STATE->ble.gps_withdraw_at || (!entering && !updating)) return Z63_ERR_BUSY;

    uint32_t record[19] = {1, 2, 1};
    uint32_t days = (fix->utc - 946684800u) / 86400;
    uint32_t year = 2000;
    while (days >= (year % 4 == 0 ? 366u : 365u))
        days -= year++ % 4 == 0 ? 366u : 365u;
    if (year > 2099) return Z63_ERR_INVALID;
    const uint8_t month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint32_t month = 0;
    for (;; ++month) {
        uint32_t length = month_days[month] + (month == 1 && year % 4 == 0);
        if (days < length) break;
        days -= length;
    }
    uint32_t seconds = fix->utc % 86400;
    record[3] = (year - 2000) | ((month + 1) << 8) | ((days + 1) << 16) |
                ((seconds / 3600) << 24);
    record[4] = (seconds / 60 % 60) | ((seconds % 60) << 8);
    gps_coord(record + 5, fix->lat_e7);
    gps_coord(record + 7, fix->lon_e7);
    record[10] = fix->altitude_m < 0 ? UINT32_MAX : 0;
    record[11] = (uint32_t)(fix->altitude_m < 0 ? -fix->altitude_m : fix->altitude_m);

    /* The idle row drops fix events. Its enter event selects the native
     * GPS row before the next FIFO message is dispatched. */
    if (!GPS_LOC_GP1A_ACTIVE)
        ((void (*)(uint32_t, uintptr_t))GPS_LOC_QUEUE_PC)(GPS_LOC_EVENT_STATUS, 1u);
    if (entering) gps_enqueue(GPS_EVENT_ENTER, NULL, 0);
    gps_enqueue(GPS_EVENT_FIX, record, sizeof(record));
    memcpy(STATE->ble.gps_record, record, sizeof(record));
    STATE->ble.gps_owner = handle;
    STATE->ble.gps_utc = fix->utc;
    return Z63_OK;
}

static z63_status_t ble_scan_unregister(void *token, z63_ble_handle_t handle)
{
    c201_ble_session_t *s = ble_session(token);
    if (!s || !handle || handle != s->handle)
        return Z63_ERR_INVALID;
    if (!ble_try_enter())
        return Z63_ERR_BUSY;
    s->handle = 0;
    uint8_t any = 0;
    for (unsigned i = 0; i < C201_BLE_SESSIONS; ++i) {
        if (STATE->ble.sessions[i].handle) {
            any = 1;
            break;
        }
    }
    STATE->ble.scan_wanted = any;
    if (!any && !STATE->ble.adv_wanted) {
        STATE->ble.bt_power_requested = 0;
        STATE->ble.bt_power_next_ms = 0;
        STATE->ble.bt_stable_mode = 0;
        STATE->ble.bt_stable_ms = 0;
    }
    ble_leave();
    gps_request_withdrawal(handle);
    return Z63_OK;
}

static z63_status_t ble_scan_read(void *token, z63_ble_handle_t handle,
                                  z63_ble_report_t *out, uint32_t capacity, uint32_t *count)
{
    c201_ble_session_t *s = ble_session(token);
    if (!s || !handle || handle != s->handle || !out || !count ||
        !capacity || capacity > C201_BLE_DEPTH)
        return Z63_ERR_INVALID;
    uint32_t tail = s->tail;
    uint32_t available = __atomic_load_n(&s->head, __ATOMIC_ACQUIRE) - tail;
    *count = capacity < available ? capacity : available;
    for (uint32_t i = 0; i < *count; ++i)
        out[i] = s->reports[(tail + i) % C201_BLE_DEPTH];
    __atomic_store_n(&s->tail, tail + *count, __ATOMIC_RELEASE);
    return Z63_OK;
}

/* C2.01 direct BCM4345C0 bring-up and BlueSDK HCI LE scan/adv bindings. */
#define BT_REQ0_PC 0x40d111acULL
#define BT_REQ1_PC 0x40d111f8ULL
#define HCI_SEND_CMD_PC 0x411d01d0ULL
#define HCI_STATE (*(const volatile uint8_t *)0xa04eb1a34ULL)
#define ME_CMD_IN_PROGRESS (*(const volatile uint32_t *)0xa04eaf940ULL)
#define BT_PERM (*(const volatile uint8_t *)0xa0331ede8ULL)
#define BT_COLD_INIT (*(const volatile uint8_t *)0xa0331edf3ULL)
#define SYSCTRL_STATE (*(const volatile uint32_t *)0xa035cef28ULL)
#define SYSCTRL_SHUTDOWN_PENDING (*(const volatile uint32_t *)0xa035cef40ULL)
#define SYSCTRL_POWER_DOWN_DONE (*(const volatile uint8_t *)0xa035cef35ULL)

static int ble_system_running(void)
{
    return SYSCTRL_STATE == 1u &&
           SYSCTRL_SHUTDOWN_PENDING == 0u &&
           SYSCTRL_POWER_DOWN_DONE == 0u;
}

static int ble_hci_entries_match(void)
{
    return *(const volatile uint32_t *)BT_REQ0_PC == 0xf81f0ffeu &&
           *(const volatile uint32_t *)BT_REQ1_PC == 0xf81e0ffeu &&
           *(const volatile uint32_t *)HCI_SEND_CMD_PC == 0xf81c0ffeu;
}

static int ble_hci_submit(uint16_t opcode, const uint8_t *params, uint8_t len)
{
    if (!ble_system_running() || HCI_STATE != 4u || BT_PERM == 0u ||
        (BT_COLD_INIT & 1u) == 0u || ME_CMD_IN_PROGRESS != 0u || len > 32u ||
        STATE->ble.hci_cmd[0] != 0u || STATE->ble.hci_cmd[1] != 0u)
        return 0;
    STATE->ble.hci_cmd[0] = 0;
    STATE->ble.hci_cmd[1] = 0;
    if (len > 0u)
        memcpy(((uint8_t *)STATE->ble.hci_cmd) + 0x13, params, len);
    uint32_t rc = ((uint32_t (*)(uint16_t, uint8_t, void *, uint8_t))HCI_SEND_CMD_PC)(
        opcode, len, STATE->ble.hci_cmd, 0u);
    return rc == 2u;
}

static void ble_ensure_bt_power(uint64_t now, int with_req0)
{
    if (!ble_system_running() || now < STATE->ble.bt_power_next_ms || !ble_hci_entries_match())
        return;
    if (!STATE->ble.bt_ddb) {
        STATE->ble.bt_ddb = ALLOC(0xae4u, 0);
        if (!STATE->ble.bt_ddb)
            return;
    }
    memset(STATE->ble.bt_ddb, 0, 0xae4u);
    uint8_t req0[4] = {0, 0, 0, 0};
    uint8_t req1[0x28];
    memset(req1, 0, sizeof(req1));
    req1[0] = 1; /* BT only; req1[1] = 0 skips Wi-Fi */
    memcpy(req1 + 0x18, &STATE->ble.bt_ddb, sizeof(STATE->ble.bt_ddb));
    if (with_req0)
        ((int (*)(const uint8_t *, void *))BT_REQ0_PC)(req0, NULL);
    ((int (*)(const uint8_t *, void *))BT_REQ1_PC)(req1, NULL);
    STATE->ble.bt_power_requested = 1;
    STATE->ble.bt_power_next_ms = now + 10000u;
    STATE->ble.bt_stable_mode = 0;
    STATE->ble.bt_stable_ms = 0;
}

static int ble_hci_work_pending(void)
{
    c201_ble_state_t *b = &STATE->ble;
    return (b->scan_wanted && b->scan_stage < 2u) ||
           (!b->scan_wanted && b->scan_stage > 0u) ||
           (b->adv_wanted && (b->adv_stage < 3u || b->adv_dirty)) ||
           (!b->adv_wanted && b->adv_stage > 0u);
}

static int ble_start_allowed(uint64_t now)
{
    uint64_t start=__atomic_load_n(&STATE->ble_start_ms,__ATOMIC_ACQUIRE);
    return start && now >= start;
}

static void ble_hci_poll(uint64_t now)
{
    c201_ble_state_t *b = &STATE->ble;
    if (!ble_system_running() || !ble_start_allowed(now) || now < b->hci_next_ms || !ble_hci_entries_match())
        return;
    if (HCI_STATE != 4u) {
        b->scan_stage = 0;
        b->adv_stage = 0;
        if (b->adv_wanted)
            b->adv_dirty = 1;
        if (b->scan_wanted || b->adv_wanted) {
            uint8_t mode = 0u;
            if (BT_PERM == 0u && BT_COLD_INIT == 0u)
                mode = 1u;
            else if (BT_PERM != 0u && BT_COLD_INIT == 2u)
                mode = 2u;
            if (mode == 0u) {
                b->bt_stable_mode = 0u;
                b->bt_stable_ms = 0u;
            } else if (mode != b->bt_stable_mode) {
                b->bt_stable_mode = mode;
                b->bt_stable_ms = now;
            } else if (now >= b->bt_stable_ms + 3000u) {
                ble_ensure_bt_power(now, mode == 1u);
            }
        } else {
            b->bt_stable_mode = 0u;
            b->bt_stable_ms = 0u;
        }
        b->hci_next_ms = now + 200u;
        return;
    }
    b->bt_stable_mode = 0u;
    b->bt_stable_ms = 0u;

    if (!b->adv_wanted && b->adv_stage != 0u) {
        uint8_t p[1] = {0x00};
        if (ble_hci_submit(0x200au, p, sizeof(p))) {
            b->adv_stage = 0;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }

    if (!b->scan_wanted && b->scan_stage != 0u) {
        uint8_t p[2] = {0x00, 0x00};
        if (ble_hci_submit(0x200cu, p, sizeof(p))) {
            b->scan_stage = 0;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }

    if (b->scan_wanted && b->scan_stage == 0u) {
        uint8_t p[7] = {0x00, 0x60, 0x00, 0x30, 0x00, 0x00, 0x00};
        if (ble_hci_submit(0x200bu, p, sizeof(p))) {
            b->scan_stage = 1;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }

    if (b->scan_wanted && b->scan_stage == 1u) {
        uint8_t p[2] = {0x01, 0x00};
        if (ble_hci_submit(0x200cu, p, sizeof(p))) {
            b->scan_stage = 2;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }

    if (b->adv_wanted && b->adv_dirty == 1u && b->adv_stage == 3u) {
        uint8_t p[1] = {0x00};
        if (ble_hci_submit(0x200au, p, sizeof(p))) {
            b->adv_stage = 0;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }

    if (b->adv_wanted && b->adv_stage == 0u) {
        uint16_t slots = b->adv_interval_slots;
        uint8_t slo = (uint8_t)(slots & 0xffu);
        uint8_t shi = (uint8_t)(slots >> 8);
        uint8_t p[15] = {slo, shi, slo, shi, b->adv_type, 0, 0, 0, 0, 0, 0, 0, 0, 0x07, 0x00};
        if (ble_hci_submit(0x2006u, p, sizeof(p))) {
            b->adv_stage = 1;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }

    if (b->adv_wanted && (b->adv_stage == 1u || (b->adv_stage == 3u && b->adv_dirty == 2u))) {
        uint8_t p[32];
        memset(p, 0, sizeof(p));
        p[0] = b->adv_ad_len;
        if (b->adv_ad_len > 0u && b->adv_ad_len <= sizeof(b->adv_ad))
            memcpy(p + 1, b->adv_ad, b->adv_ad_len);
        if (ble_hci_submit(0x2008u, p, sizeof(p))) {
            if (b->adv_stage == 1u)
                b->adv_stage = 2;
            b->adv_dirty = 0;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }

    if (b->adv_wanted && b->adv_stage == 2u) {
        uint8_t p[1] = {0x01};
        if (ble_hci_submit(0x200au, p, sizeof(p))) {
            b->adv_stage = 3;
            b->hci_next_ms = now + 40u;
        } else {
            b->hci_next_ms = now + 20u;
        }
        return;
    }
}

static z63_status_t ble_adv_stop(void *token)
{
    if (!ble_session(token))
        return Z63_ERR_INVALID;
    STATE->ble.adv_wanted = 0;
    STATE->ble.adv_dirty = 0;
    return Z63_OK;
}

static z63_status_t ble_adv_set(void *token, const z63_ble_adv_req_t *req)
{
    if (!ble_session(token) || !req || req->struct_size != sizeof(*req) ||
        (req->flags & ~Z63_BLE_ADV_F_CONNECTABLE) != 0u || req->reserved != 0u ||
        req->payload_len == 0u || req->payload_len > sizeof(req->payload) ||
        req->interval_us < 20000u)
        return Z63_ERR_INVALID;
    if (!ble_hci_entries_match())
        return Z63_ERR_UNSUPPORTED;

    c201_ble_state_t *b = &STATE->ble;
    memset(b->adv_ad, 0, sizeof(b->adv_ad));
    b->adv_ad[0] = (uint8_t)(req->payload_len + 3u);
    b->adv_ad[1] = 0xffu;
    b->adv_ad[2] = (uint8_t)(req->company_id & 0xffu);
    b->adv_ad[3] = (uint8_t)(req->company_id >> 8);
    memcpy(b->adv_ad + 4, req->payload, req->payload_len);
    b->adv_ad_len = (uint8_t)(req->payload_len + 4u);

    uint8_t type = (req->flags & Z63_BLE_ADV_F_CONNECTABLE) ? 0x00u : 0x03u;
    uint32_t slots = req->interval_us / 625u;
    /* Spec minimum: 20ms for ADV_IND, 100ms for NONCONN; an out-of-range
     * value is rejected by the controller, which keeps its 1.28s default. */
    uint32_t min_slots = type == 0x00u ? 0x20u : 0xa0u;
    if (slots < min_slots) slots = min_slots;
    if (slots > 0x4000u) slots = 0x4000u;

    if (!b->adv_wanted || b->adv_stage < 3u || b->adv_interval_slots != (uint16_t)slots ||
        b->adv_type != type) {
        b->adv_interval_slots = (uint16_t)slots;
        b->adv_type = type;
        b->adv_wanted = 1;
        b->adv_dirty = 1;
    } else {
        b->adv_dirty = 2;
    }
    return Z63_OK;
}

static z63_status_t ble_defer(void (*action)(void *), void *ctx)
{
    uintptr_t pc = (uintptr_t)action;
    for (unsigned i = 0; i < C201_BLE_SESSIONS; ++i) {
        c201_ble_session_t *s = &STATE->ble.sessions[i];
        if (!s->image_text || pc < s->image_text || pc - s->image_text >= s->image_text_size)
            continue;
        if (s->action)
            return Z63_ERR_BUSY;
        s->action_ctx = ctx;
        s->action = action;
        return Z63_OK;
    }
    return Z63_ERR_DENIED;
}

static uint64_t ble_uptime_ms(void)
{
    uint64_t counter, hz;
    __asm__ volatile("mrs %0, cntpct_el0\n mrs %1, cntfrq_el0" : "=r"(counter), "=r"(hz));
    return hz >= 1000 ? counter / (hz / 1000) : 0;
}

static int ble_poll_ready(void)
{
    uint64_t now = ble_uptime_ms();
    if (STATE->ble.gps_withdraw_at && now >= STATE->ble.gps_withdraw_at)
        return 1;
    if (ble_start_allowed(now) && ble_hci_work_pending() && now >= STATE->ble.hci_next_ms)
        return 1;
    for (unsigned i = 0; i < C201_BLE_SESSIONS; ++i) {
        c201_ble_session_t *s = &STATE->ble.sessions[i];
        if (__atomic_load_n(&s->published, __ATOMIC_ACQUIRE) &&
            s->action && now >= s->next_poll)
            return 1;
    }
    return 0;
}

static void ble_poll(void)
{
    uint64_t now = ble_uptime_ms();
    for (unsigned i = 0; i < C201_BLE_SESSIONS; ++i) {
        c201_ble_session_t *s = &STATE->ble.sessions[i];
        if (!__atomic_load_n(&s->published, __ATOMIC_ACQUIRE) ||
            !s->action || now < s->next_poll)
            continue;
        void (*action)(void *) = s->action;
        s->action = NULL;
        s->next_poll = now + 20;
        s->polling = 1;
        action(s->action_ctx);
        s->polling = 0;
    }
    gps_poll_withdrawal(now);
    ble_hci_poll(now);
}

static int ble_bind(z63_api_t *api, const z63_loaded_module_t *module)
{
    if (!(api->caps & ZMOD_CAP_BLE))
        return 1;
    for (unsigned i = 0; i < C201_BLE_SESSIONS; ++i) {
        c201_ble_session_t *s = &STATE->ble.sessions[i];
        if (s->image_text)
            continue;
        for (unsigned j = 0; j < module->info.segment_count; ++j) {
            const z63_zmod_segment_t *seg = &module->info.segments[j];
            if (!(seg->flags & ZMOD_SEG_X))
                continue;
            if ((uintptr_t)module->entry_code < (uintptr_t)module->image_base + seg->offset ||
                (uintptr_t)module->entry_code - (uintptr_t)module->image_base - seg->offset >= seg->size)
                continue;
            s->image_text = (uintptr_t)module->image_base + seg->offset;
            s->image_text_size = seg->size;
            STATE->ble_ops = (z63_ble_ops_t){
                sizeof(z63_ble_ops_t), Z63_BLE_ABI_V1,
                ble_adv_set, ble_adv_stop, ble_scan_register, ble_scan_unregister, ble_scan_read
            };
            api->ble = &STATE->ble_ops;
            api->ble_session = s;
            api->ble_gps_publish = ble_gps_publish;
            if (api->caps & ZMOD_CAP_UI_MENU) {
                api->menu_defer = ble_defer;
                api->uptime_ms = ble_uptime_ms;
            }
            STATE->ble.initializing = s;
            return 1;
        }
        return 0;
    }
    return 0;
}
