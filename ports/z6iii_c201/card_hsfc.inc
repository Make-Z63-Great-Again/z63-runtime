/* DO_NOT_FLASH. C2.01 Phase 7/9 menu-only hooks, resident in Port RX RAM.
 * No capture/writer backend is enabled. Never place payloads in EG caves. */
#define C201_CAP_UPDATE         0x41005c88
#define C201_REC_TABLE          0xa0296fad0ULL
#define C201_REC_STRIDE         0x68
#define C201_REC_QUAL_201A      113
#define C201_REC_STAR_201C      116
#define C201_CB_MODE            0x406dbec0
#define C201_CB_QCODE           0x406db6c8
#define C201_CB_OCODE           0x406db7ac
#define C201_CB_STAR            0x406db894
#define C201_PROP_GET           0x406d9b94
#define C201_EVENT_SET          0x406d9b38
#define C201_GUI_GET            0x403ffcd0
#define C201_DOP_GET            0x40d5848c
#define C201_G_QFULL            0xa0405f584ULL
#define C201_G_QCOUNT           0xa0405f588ULL
#define C201_G_QLIST            0xa0405f58cULL
#define C201_G_SVC_EVENT        0xa0405efb0ULL

static int c201_hsfc_release_mode(uint32_t mode)
{
    return mode == 6 || mode == 3 || mode == 5; /* C15/C30/C60; C120 == 4. */
}

#define GET(address) ((uint32_t (*)(uint32_t))(uintptr_t)(address))
#define CALLBACK(address) ((uint32_t (*)(uint32_t, uint8_t *))(uintptr_t)(address))
#define WORD(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define BYTE(address) (*(volatile uint8_t *)(uintptr_t)(address))

enum {
    RELEASE_MODE = 0x2026,
    RELEASE_GROUP = 0x2100,
    SPECIAL_MODE = 0x208c,
    ACTIVE_TYPE = 0x201a,
    ACTIVE_STAR = 0x201c,
    QUALITY_TYPE = 0x06000502,
    QUALITY_GRADE = 0x06000503,
    QUALITY_STAR = 0x06000504,
    HSFC_QUALITY = 0x04000f64,
};

static int menu_active(void)
{
    return STATE->hsfc_enabled && c201_hsfc_release_mode(GET(C201_PROP_GET)(RELEASE_MODE)) &&
           GET(C201_PROP_GET)(RELEASE_GROUP) == 1 &&
           GET(C201_PROP_GET)(SPECIAL_MODE) == 0;
}

static uint32_t hsfc_gui_mode(uint32_t id)
{
    uint32_t mode = GET(C201_GUI_GET)(id);
    return STATE->hsfc_enabled && id == RELEASE_MODE && c201_hsfc_release_mode(mode) ? 0 : mode;
}

static uint32_t hsfc_dial_mode(uint32_t id)
{
    uint32_t mode = GET(C201_DOP_GET)(id);
    return STATE->hsfc_enabled && id == RELEASE_MODE && c201_hsfc_release_mode(mode) ? 0 : mode;
}

struct capability {
    uint32_t id;
    uint32_t status;
};

static uint32_t hsfc_cap_update(struct capability **records, uint32_t count)
{
    /* Status 0 offers the property to the controls. Keep its value list. */
    if (records && count <= 512 && menu_active()) {
        for (uint32_t i = 0; i < count; ++i) {
            struct capability *record = records[i];
            if (!record)
                continue;
            if (record->id >= QUALITY_TYPE && record->id <= QUALITY_STAR &&
                record->status == 1)
                record->status = 0;
            if (record->id == HSFC_QUALITY && record->status == 0)
                record->status = 1;
        }
    }
    return ((uint32_t (*)(struct capability **, uint32_t))C201_CAP_UPDATE)(records, count);
}

static uint32_t hsfc_quality_code(uint32_t value, uint8_t *record)
{
    if (!menu_active())
        return CALLBACK(C201_CB_QCODE)(value, record);

    volatile uint32_t *slot = *(volatile uint32_t **)(record + 0x48);
    uint32_t type = GET(C201_PROP_GET)(QUALITY_TYPE);
    uint32_t grade = GET(C201_PROP_GET)(QUALITY_GRADE);
    uint32_t code;
    /* Match the ordinary quality callback's RAW and JPEG display codes. */
    if (type == 1)
        code = 3;
    else if (grade < 3 && (type == 0 || type == 3))
        code = grade + (type == 3 ? 5 : 0);
    else
        return CALLBACK(C201_CB_QCODE)(value, record);

    if (*slot == code)
        return 0;
    *slot = code;
    record[0x58] = 1;
    return 1;
}

static uint32_t hsfc_quality_star(uint32_t value, uint8_t *record)
{
    if (menu_active())
        value = GET(C201_PROP_GET)(QUALITY_STAR);
    return CALLBACK(C201_CB_STAR)(value, record);
}

/* The GUI property service owns this queue while it invokes callbacks. */
static void queue_record(uint32_t index, uint32_t source)
{
    uintptr_t record = C201_REC_TABLE + C201_REC_STRIDE * index;
    WORD(record + 0x10) = GET(C201_PROP_GET)(source);
    BYTE(record + 0x29) = 1;
    uint32_t count = WORD(C201_G_QCOUNT);
    if (count <= 0x7e) {
        WORD(C201_G_QLIST + 4 * count) = index;
        WORD(C201_G_QCOUNT) = count + 1;
    } else {
        BYTE(C201_G_QFULL) = 1;
    }
    ((void (*)(uintptr_t, uint32_t))C201_EVENT_SET)(C201_G_SVC_EVENT, 4);
}

static uint32_t hsfc_ordinary_code(uint32_t value, uint8_t *record)
{
    uint32_t changed = CALLBACK(C201_CB_OCODE)(value, record);
    if (menu_active())
        queue_record(C201_REC_QUAL_201A, ACTIVE_TYPE);
    return changed;
}

static uint32_t hsfc_ordinary_star(uint32_t value, uint8_t *record)
{
    uint32_t changed = CALLBACK(C201_CB_STAR)(value, record);
    if (menu_active())
        queue_record(C201_REC_STAR_201C, ACTIVE_STAR);
    return changed;
}

static uint32_t hsfc_display_mode(uint32_t value, uint8_t *record)
{
    uint32_t changed = CALLBACK(C201_CB_MODE)(value, record);
    queue_record(C201_REC_QUAL_201A, ACTIVE_TYPE);
    queue_record(C201_REC_STAR_201C, ACTIVE_STAR);
    return changed;
}

/* Preflight the complete set before any write. Pointers target resident Port
 * code, so failed module initialization cannot leave dangling plugin code. */
typedef struct { uintptr_t pc, original, target; uint32_t link; } hsfc_branch_t;
typedef struct { uint32_t index; uintptr_t original, target; } hsfc_callback_t;

static int hsfc_hooks(int enable)
{
    hsfc_branch_t branches[] = {
        {0x403bddac, C201_GUI_GET, 0, 1},
        {0x40d48480, C201_DOP_GET, 0, 1},
        {0x40d4ed70, C201_DOP_GET, 0, 1},
        {0x40ea67a4, C201_CAP_UPDATE, 0, 0},
        {0x40ea8b58, C201_CAP_UPDATE, 0, 1},
        {0x40f0d724, C201_CAP_UPDATE, 0, 1},
        {0x41005c78, C201_CAP_UPDATE, 0, 1},
    };
    hsfc_callback_t callbacks[] = {
        {93, C201_CB_MODE, 0},
        {112, C201_CB_QCODE, 0},
        {113, C201_CB_QCODE, 0},
        {114, C201_CB_OCODE, 0},
        {115, C201_CB_OCODE, 0},
        {116, C201_CB_STAR, 0},
        {117, C201_CB_STAR, 0},
        {129, C201_CB_MODE, 0},
        {130, C201_CB_MODE, 0},
    };
    branches[0].target = (uintptr_t)hsfc_gui_mode;
    branches[1].target = (uintptr_t)hsfc_dial_mode;
    branches[2].target = (uintptr_t)hsfc_dial_mode;
    branches[3].target = (uintptr_t)hsfc_cap_update;
    branches[4].target = (uintptr_t)hsfc_cap_update;
    branches[5].target = (uintptr_t)hsfc_cap_update;
    branches[6].target = (uintptr_t)hsfc_cap_update;
    callbacks[0].target = (uintptr_t)hsfc_display_mode;
    callbacks[1].target = (uintptr_t)hsfc_quality_code;
    callbacks[2].target = (uintptr_t)hsfc_quality_code;
    callbacks[3].target = (uintptr_t)hsfc_ordinary_code;
    callbacks[4].target = (uintptr_t)hsfc_ordinary_code;
    callbacks[5].target = (uintptr_t)hsfc_quality_star;
    callbacks[6].target = (uintptr_t)hsfc_ordinary_star;
    callbacks[7].target = (uintptr_t)hsfc_display_mode;
    callbacks[8].target = (uintptr_t)hsfc_display_mode;
    uint32_t before[7], after[7];
    int installed = STATE->hsfc_installed;
    for (unsigned i = 0; i < 7; ++i) {
        const hsfc_branch_t *h = &branches[i];
        intptr_t delta = (intptr_t)h->target - (intptr_t)h->pc;
        if ((delta & 3) || delta < -(1 << 27) || delta >= (1 << 27))
            return 0;
        uint32_t op = h->link ? 0x94000000u : 0x14000000u;
        uint32_t stock = op | (((h->original - h->pc) / 4) & 0x03ffffffu);
        uint32_t hook = op | ((uint32_t)(delta / 4) & 0x03ffffffu);
        before[i] = installed ? hook : stock;
        after[i] = enable ? hook : stock;
        if (*(const volatile uint32_t *)h->pc != before[i] ||
            *(const volatile uint32_t *)(h->pc + DELTA) != before[i])
            return 0;
    }
    for (unsigned i = 0; i < 9; ++i) {
        const hsfc_callback_t *h = &callbacks[i];
        uintptr_t slot = C201_REC_TABLE + C201_REC_STRIDE * h->index + 0x30;
        if (*(const volatile uintptr_t *)slot != (installed ? h->target : h->original))
            return 0;
    }
    if (installed == enable)
        return 1;
    /* Disable behavior before removal. Install behavior is published last. */
    STATE->hsfc_enabled = 0;
    for (unsigned i = 0; i < 7; ++i) {
        uintptr_t pc = branches[i].pc;
        *(volatile uint32_t *)(pc + DELTA) = after[i];
        hsfc_sync_instruction(pc + DELTA, pc);
    }
    for (unsigned i = 0; i < 9; ++i) {
        const hsfc_callback_t *h = &callbacks[i];
        uintptr_t slot = C201_REC_TABLE + C201_REC_STRIDE * h->index + 0x30;
        __atomic_store_n((uintptr_t *)slot, enable ? h->target : h->original, __ATOMIC_RELEASE);
    }
    STATE->hsfc_installed = enable;
    __atomic_store_n(&STATE->hsfc_enabled, enable, __ATOMIC_RELEASE);
    return 1;
}

static uint32_t hsfc_crc32(const void *data, size_t n)
{
    const uint8_t *p = data;
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (uint32_t)-(int32_t)(crc & 1));
    }
    return ~crc;
}

/* The logical 20-byte plugin record is a session-only CAS. Reject corrupt or
 * unsupported profiles before allocation or touching any native hook. */
static z63_status_t hsfc_write(const void *expected, const void *next, size_t n)
{
    uint32_t value[5];
    if (n != sizeof(value))
        return Z63_ERR_INVALID;
    memcpy(value, next, n);
    static const uint32_t fps[] = {0, 15, 30, 60};
    static const uint32_t depth[] = {0, 8, 12, 16};
    if (value[0] >= 4 || value[1] != fps[value[0]] || value[2] != depth[value[0]] ||
        (value[3] & ~3u) || (value[0] ? !(value[3] & 1u) : value[3] != 0) ||
        value[4] != hsfc_crc32(next, 16))
        return Z63_ERR_INVALID;
    uint8_t *record = STATE->records[10];
    if (!record) {
        uint32_t stock[5] = {0};
        stock[4] = hsfc_crc32(stock, 16);
        if (memcmp(expected, stock, n))
            return Z63_ERR_MISMATCH;
        record = ALLOC(n, 0);
        if (!record)
            return Z63_ERR_NOMEM;
        memcpy(record, stock, n);
    } else if (STATE->record_sizes[10] != n || memcmp(record, expected, n)) {
        return Z63_ERR_MISMATCH;
    }
    if (!hsfc_hooks(value[0] != 0)) {
        if (!STATE->records[10]) FREE(record);
        return Z63_ERR_MISMATCH;
    }
    STATE->records[10] = record;
    STATE->record_sizes[10] = n;
    memcpy(record, next, n);
    return Z63_OK;
}

#undef GET
#undef CALLBACK
#undef WORD
#undef BYTE
