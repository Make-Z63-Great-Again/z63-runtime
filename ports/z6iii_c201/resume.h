/* Pure bookkeeping for a power-down that the body cancels. The switch can be
 * turned back on before the RTOS stops. The same session then continues, no
 * boot or card event follows, and the Loader does not run BOOT again. */
#ifndef Z63_C201_RESUME_H
#define Z63_C201_RESUME_H
#include <stdint.h>

enum { RESUME_SETTLE_MS = 500, RESUME_WORDS = 24 };
typedef struct {
    uint32_t count;
    struct { uintptr_t address; uint32_t word; } item[RESUME_WORDS];
} resume_words_t;

static inline int resume_running(uint32_t state, uint32_t pending, uint8_t down)
{
    return state == 1u && !pending && !down;
}

/* True once the body has run without a break for RESUME_SETTLE_MS after the
 * hooks were withdrawn. A brief wake that ends in another shutdown is not enough. */
static inline int resume_due(int withdrawn, int running, uint64_t now, uint64_t *since)
{
    if (!withdrawn || !running) {
        *since = 0;
        return 0;
    }
    if (!*since) {
        *since = now ? now : 1;
        return 0;
    }
    return now - *since >= RESUME_SETTLE_MS;
}

/* Remember an installed word before the stock word replaces it. */
static inline void resume_save(resume_words_t *saved, uintptr_t address, uint32_t word)
{
    if (saved && saved->count < RESUME_WORDS) {
        saved->item[saved->count].address = address;
        saved->item[saved->count++].word = word;
    }
}
#endif
