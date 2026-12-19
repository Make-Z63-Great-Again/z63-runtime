/* C2.01 RAM recorder callbacks. */
#include "writer_bridge.h"

static int inside(uintptr_t pc) { return !(pc & 3) && pc >= BRIDGE->owner && pc < BRIDGE->end; }

void dispatch(unsigned event, uintptr_t writer, uint8_t *matrix)
{
    /* OEM resolver is shadowed again at boot. Reject retained session RAM
     * unless this boot published a native port and completed activation. */
    uint32_t branch = *(volatile uint32_t *)0x403edb18ULL;
    uintptr_t target = 0x403edb18ULL + ((branch & 0x03ffffffu) << 2);
    if (branch >> 26 != 5 || target < 0x40a10000 || target >= 0x40a30000 || !writer ||
        (writer & 3) || *(volatile uint64_t *)0xa165f0000ULL != 0x334d31545233365aULL ||
        *(volatile int32_t *)0xa165f0008ULL != 0 ||
        __atomic_load_n(&BRIDGE->ready, __ATOMIC_ACQUIRE) != WRITER_READY)
        return;
    uint32_t idle = 0;
    if (!__atomic_compare_exchange_n(&BRIDGE->busy, &idle, 1, 0, __ATOMIC_SEQ_CST,
                                     __ATOMIC_RELAXED)) {
        /* Never wait in the recorder. A missed close would permit stale pose. */
        __atomic_store_n(&BRIDGE->ready, 0, __ATOMIC_RELEASE);
        return;
    }
    if (__atomic_load_n(&BRIDGE->ready, __ATOMIC_SEQ_CST) == WRITER_READY &&
        BRIDGE->owner >= 0x40a30000 && BRIDGE->end <= 0x40b20000 &&
        inside((uintptr_t)BRIDGE->sample) && inside((uintptr_t)BRIDGE->matrix) &&
        inside((uintptr_t)BRIDGE->close)) {
        if (event == 0) {
            uint32_t p = *(volatile uint32_t *)0xa03393298ULL;
            uint32_t q = *(volatile uint32_t *)0xa03423920ULL;
            int32_t deg = p != q ? -1 : p == 1 ? 270 : p == 2 ? 90 : p == 0 ? 0 : -1;
            BRIDGE->sample(writer, 0, deg);
        } else if (event == 1 && matrix) {
            BRIDGE->matrix(writer, matrix, *(uint32_t *)(writer + 0x518),
                           *(uint32_t *)(writer + 0x51c));
        } else if (event == 2)
            BRIDGE->close(writer);
    }
    __atomic_store_n(&BRIDGE->busy, 0, __ATOMIC_RELEASE);
}
