/* Clone the 24 OEM rows once, after module initialization. */
enum { MY_STOCK = 24, MY_WIDGET = 0x3e4e };
typedef struct {
    uint64_t event, callback, predicate, target;
} resident_event_t;
typedef struct {
    _Alignas(8) uint8_t descriptor[0x50];
    uintptr_t callbacks[5];
    const resident_event_t *events[MY_STOCK + 2];
    resident_event_t actions[16];
    uint8_t rows[MY_STOCK + 1][0x2c];
    uint16_t title[32];
    uintptr_t *stock_callbacks;
} resident_t;
#define MY_MENU ((uint8_t *)0xa0291a7f0ULL)
#define MY_DESC ((uint8_t *)0xa028cd750ULL)
#define MY_POPULATE 0x405a4c18ULL
#define MY_ALLOC ((void *(*)(uint32_t, uint32_t))0x40d32d00ULL)
#define MY_FREE ((void (*)(void *))0x40d32d40ULL)
static int my_ram(const void *p)
{
    uintptr_t a = (uintptr_t)p;
    return !(a & 7) && a >= 0xa00000000ULL && a <= 0xa3ffff000ULL;
}

static resident_t *resident_state(void)
{
    resident_t *r = __atomic_load_n((resident_t **)(MY_MENU + 0x50), __ATOMIC_ACQUIRE);
    if (!my_ram(r) || (void *)r == MY_DESC || *(void **)(r->descriptor + 0x10) != r->rows ||
        *(void **)(r->descriptor + 0x18) != r->events ||
        *(uint16_t *)(r->descriptor + 0x20) != MY_STOCK + 1 ||
        *(void **)(MY_MENU + 0x28) != r->callbacks)
        return NULL;
    return r;
}

static void resident_label_update(resident_t *r)
{
    uint8_t *row = ((void *(*)(void *, uint32_t))0x403c0960ULL)(MY_MENU, MY_STOCK);
    if (!my_ram(row) || *(uint32_t *)row != MY_WIDGET)
        return;
    void *parent = *(void **)(row + 0x40);
    void *prior = *(void **)(row + 0x68);
    if ((parent && !my_ram(parent)) || (prior && !my_ram(prior)))
        return;
    if (!((uint32_t (*)(void *, uint32_t, uint32_t))0x40331d04ULL)(row, 2, 0x2e4))
        return;
    ((void (*)(void *))0x40337570ULL)(row);
    uint8_t *cache = *(uint8_t **)(row + 0x68);
    if (!my_ram(cache) || *(void **)cache != row || *(uint32_t *)(cache + 0x44) != 4 ||
        *(uint32_t *)(cache + 0x124) != 0x2e4)
        return;
    const uint16_t *title = u"Z63RT";
    unsigned n = 0;
    while (n < 31 && title[n]) {
        r->title[n] = title[n];
        ++n;
    }
    r->title[n] = 0;
    *(uint16_t **)(cache + 0x28) = *(uint16_t **)(cache + 0x80) = r->title;
    *(uint32_t *)(cache + 0x30) = *(uint32_t *)(cache + 0x34) = n * 2;
    row[0x3c] = 1;
    ((void (*)(void *, uint32_t, uint32_t))0x403c2f78ULL)(MY_MENU, MY_STOCK, 0);
}
static void resident_populate(void *menu)
{
    ((void (*)(void *))MY_POPULATE)(menu);
    resident_t *r = resident_state();
    if (menu == MY_MENU && r)
        resident_label_update(r);
}

static void resident_activate(void *event)
{
    (void)event;
    if (resident_state() && *(volatile uint64_t *)0xa165f0000ULL == 0x334d31545233365aULL &&
        !*(volatile int32_t *)0xa165f0008ULL &&
        (*(volatile uint32_t *)0x403edb18ULL & 0xfc000000u) == 0x14000000u)
        ((uint32_t (*)(uint32_t, uint32_t))0x403be714ULL)(2, 0x7000);
}
static void unpublish_my_menu(void)
{
    resident_t *r = resident_state();
    if (!r)
        return;
    uint8_t *m = MY_MENU;
    __atomic_store_n((uint8_t **)(m + 0x50), MY_DESC, __ATOMIC_RELEASE);
    if (my_ram(r->stock_callbacks))
        __atomic_store_n((uintptr_t **)(m + 0x28), r->stock_callbacks, __ATOMIC_RELEASE);
}
/* Relink the copy that unpublish_my_menu() detached. Its storage is never freed. */
static void relink_my_menu(resident_t *r)
{
    uint8_t *m = MY_MENU;
    if (!r || *(uint32_t *)m != 0x03f70002 || *(void **)(m + 0x50) != MY_DESC ||
        *(void **)(m + 0x28) != r->stock_callbacks)
        return;
    __atomic_store_n((uintptr_t **)(m + 0x28), r->callbacks, __ATOMIC_RELEASE);
    __atomic_store_n((uint8_t **)(m + 0x50), r->descriptor, __ATOMIC_RELEASE);
}
static int publish_my_menu(void)
{
    uint8_t *m = MY_MENU, *desc = MY_DESC;
    if (*(uint32_t *)m != 0x03f70002 || *(void **)(m + 0x50) != desc ||
        *(uint32_t *)desc != 0x80001002 || *(uint16_t *)(desc + 0x20) != MY_STOCK ||
        *(uintptr_t *)(desc + 0x10) != 0xa034a68b8ULL ||
        *(uintptr_t *)(desc + 0x18) != 0xa034a6cd8ULL)
        return 0;
    uintptr_t *cb = *(uintptr_t **)(m + 0x28);
    if (!my_ram(cb) || cb[0] != MY_POPULATE)
        return 0;
    const resident_event_t *leaf = *(const resident_event_t *const *)0x43e37520ULL;
    if (!leaf)
        return 0;
    resident_t *r = MY_ALLOC(sizeof(*r), 0);
    if (!r)
        return 0;
    memset(r, 0, sizeof(*r));
    memcpy(r->descriptor, desc, sizeof(r->descriptor));
    memcpy(r->callbacks, cb, sizeof(r->callbacks));
    r->stock_callbacks = cb;
    memcpy(r->rows, *(void **)(desc + 0x10), MY_STOCK * 0x2c);
    memcpy(r->events, *(void **)(desc + 0x18), MY_STOCK * sizeof(*r->events));
    for (unsigned i = 0; i < MY_STOCK; i++)
        if (*(uint32_t *)(r->rows[i] + 0x18) == MY_WIDGET) {
            MY_FREE(r);
            return 0;
        }
    uint8_t *row = r->rows[MY_STOCK];
    memcpy(row, (const void *)0x43d345d4ULL, 0x2c);
    *(uint32_t *)row = 0;
    *(uint32_t *)(row + 4) = 0xffff;
    *(uint32_t *)(row + 0x18) = MY_WIDGET;
    memcpy(r->actions, leaf, sizeof(r->actions));
    for (unsigned i = 0; i < 16; i++) {
        resident_event_t *e = &r->actions[i];
        if (e->event == 0x2b3 || e->event == 0x2b8 || e->event == 0x2cc || e->event == 0x2db) {
            e->callback = (uintptr_t)resident_activate;
            e->predicate = 0;
            e->target = 0x712;
        }
    }
    r->events[MY_STOCK] = r->actions;
    r->callbacks[0] = (uintptr_t)resident_populate;
    *(void **)(r->descriptor + 0x10) = r->rows;
    *(void **)(r->descriptor + 0x18) = r->events;
    *(uint16_t *)(r->descriptor + 0x20) = MY_STOCK + 1;
    /* Do not replace a descriptor that changed during allocation. */
    if (__atomic_load_n((void **)(m + 0x50), __ATOMIC_ACQUIRE) != desc ||
        !__atomic_compare_exchange_n((uintptr_t **)(m + 0x28), &cb, r->callbacks, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        MY_FREE(r);
        return 0;
    }

    /* The UI may already hold our callbacks. Keep their storage pinned. */
    if (__atomic_compare_exchange_n((uint8_t **)(m + 0x50), &desc, r->descriptor, 0,
                                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return 1;
    uintptr_t *ours = r->callbacks;
    (void)__atomic_compare_exchange_n((uintptr_t **)(m + 0x28), &ours, cb, 0, __ATOMIC_ACQ_REL,
                                      __ATOMIC_ACQUIRE);
    return 0;
}
