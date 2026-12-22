#define C201_BLE_SESSIONS 4u
#define C201_BLE_DEPTH 16u

typedef struct {
    z63_ble_report_t reports[C201_BLE_DEPTH];
    uint32_t head, tail, dropped, sequence;
    z63_ble_handle_t handle;
    z63_ble_scan_filter_t filter;
    void (*action)(void *);
    void *action_ctx;
    uintptr_t image_text;
    size_t image_text_size;
    uint64_t next_poll;
    unsigned published, polling;
} c201_ble_session_t;

typedef struct {
    c201_ble_session_t sessions[C201_BLE_SESSIONS];
    c201_ble_session_t *initializing;
    uint32_t admission, generation, installed;
    z63_ble_handle_t gps_owner;
    uint32_t gps_utc;
    uint64_t gps_withdraw_at;
    uint32_t gps_record[19];
    uint64_t hci_cmd[8];       /* 64-byte aligned BlueSDK HciCommand buffer */
    uint64_t hci_next_ms;
    uint64_t bt_power_next_ms;
    uint64_t bt_stable_ms;
    void *bt_ddb;
    uint16_t adv_interval_slots;
    uint8_t bt_power_requested;
    uint8_t bt_stable_mode;    /* 0=none, 1=idle(0/0), 2=wifi_only(1/2) */
    uint8_t scan_wanted;
    uint8_t scan_stage;        /* 0=idle, 1=params_sent, 2=active */
    uint8_t adv_wanted;
    uint8_t adv_dirty;         /* 0=clean, 1=full_reconfig, 2=data_only */
    uint8_t adv_stage;         /* 0=idle, 1=params_sent, 2=data_sent, 3=active */
    uint8_t adv_ad_len;
    uint8_t adv_ad[31];
    uint8_t adv_type;          /* HCI adv type: 0x00 ADV_IND, 0x03 ADV_NONCONN_IND */
} c201_ble_state_t;
