
extern void recorder(void) __attribute__((visibility("hidden")));
static const uint32_t sites[3] = {0x40ce5f54, 0x40cf15fc, 0x40cf0878};
static const uint32_t orig[3] = {0xb9455e88, 0x97ffd199, 0x94000d5a};
static int writer_matches(void)
{
    if ((uintptr_t)recorder - 0x40a10000ULL >= (0x20000 - 12))
        return 0;
    for (unsigned i = 0; i < 3; i++) {
        uintptr_t a = sites[i], r, w;
        __asm__ volatile("at s1e1r,%2\n isb\n mrs %0,par_el1\n at s1e1w,%3\n isb\n mrs %1,par_el1"
                         : "=&r"(r), "=&r"(w)
                         : "r"(a), "r"(a + DELTA)
                         : "memory");
        if (((r | w) & 1) || ((r ^ w) & 0xfffffffff000ULL) ||
            ((w & 0xfffffffff000ULL) != ((a + DELTA) & ~4095ULL)))
            return 0;
        if (*(volatile uint32_t *)a != orig[i] || *(volatile uint32_t *)(a + DELTA) != orig[i])
            return 0;
    }
    /* The sample trampoline uses x21 only until this OEM mov w21,w3. */
    return *(volatile uint32_t *)(uintptr_t)(sites[0] + 4) == 0x2a0303f5;
}

/* Keep callbacks dormant until the complete set has been verified.
 * Never undo a write that belongs to a different owner. */
static int writer_deploy(void)
{
    if (!writer_matches())
        return 0;
    unsigned installed = 0;
    uint32_t code[3];
    for (unsigned i = 0; i < 3; i++) {
        uintptr_t a = sites[i];
        code[i] =
            (i ? 0x94000000 : 0x14000000) | ((((uintptr_t)recorder + 4 * i - a) >> 2) & 0x3ffffff);
        uint32_t before = orig[i];
        if (!__atomic_compare_exchange_n((uint32_t *)(a + DELTA), &before, code[i], 0,
                                         __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            break;
        ++installed;
        z63_c201_cache_sync_exec((void *)(a + DELTA), 4);
    }
    int ok = installed == 3;
    for (unsigned i = 0; i < installed; i++)
        if (*(volatile uint32_t *)(uintptr_t)sites[i] != code[i])
            ok = 0;
    if (!ok) {
        while (installed) {
            unsigned i = --installed;
            uintptr_t a = sites[i] + DELTA;
            if (__atomic_compare_exchange_n((uint32_t *)a, &code[i], orig[i], 0, __ATOMIC_ACQ_REL,
                                            __ATOMIC_ACQUIRE))
                z63_c201_cache_sync_exec((void *)a, 4);
        }
    }
    return ok;
}
#include "writer_bridge.h"
_Static_assert(sizeof(services_t) <= 0xff00 && sizeof(writer_bridge_t) <= 256,
               "writer bridge overlaps state");

static int writer_pc(uintptr_t pc)
{
    return !(pc & 3) && pc >= STATE->initializing_text &&
           pc - STATE->initializing_text < STATE->initializing_size;
}

static z63_status_t attach_writer(void (*sample)(uintptr_t, uint32_t, int32_t),
                                  void (*matrix)(uintptr_t, uint8_t *, uint32_t, uint32_t),
                                  void (*close_fn)(uintptr_t))
{
    if (!writer_pc((uintptr_t)sample) || !writer_pc((uintptr_t)matrix) ||
        !writer_pc((uintptr_t)close_fn))
        return Z63_ERR_DENIED;
    if (BRIDGE->ready || BRIDGE->pending)
        return Z63_ERR_BUSY;
    BRIDGE->owner = STATE->initializing_text;
    BRIDGE->end = BRIDGE->owner + STATE->initializing_size;
    BRIDGE->sample = sample;
    BRIDGE->matrix = matrix;
    BRIDGE->close = close_fn;
    BRIDGE->pending = 1;
    return Z63_OK;
}

static z63_status_t detach_writer(void)
{
    __atomic_store_n(&BRIDGE->ready, 0, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&BRIDGE->busy, __ATOMIC_SEQ_CST))
        return Z63_ERR_BUSY;
    BRIDGE->pending = 0;
    return Z63_OK;
}

static void writer_prepare(void) { memset(BRIDGE, 0, sizeof(*BRIDGE)); }

static void writer_offer(z63_api_extended_t *api)
{
    api->video_writer = NULL;
    if ((api->base.caps & ZMOD_CAP_UI_MENU) && writer_matches()) {
        STATE->writer_ops = (z63_writer_service_t){attach_writer, detach_writer};
        api->video_writer = &STATE->writer_ops;
    }
}

static void writer_publish(void)
{
    if (BRIDGE->pending) {
        BRIDGE->pending = 0;
        if (writer_deploy())
            __atomic_store_n(&BRIDGE->ready, WRITER_READY, __ATOMIC_RELEASE);
    }
}
