/* A shutdown that is cancelled must bring the withdrawn hooks back once. */
#include <assert.h>
#include <stdio.h>
#include "../ports/z6iii_c201/resume.h"

static int step(int withdrawn, uint32_t state, uint32_t pending, uint8_t down,
                uint64_t now, uint64_t *since)
{
    return resume_due(withdrawn, resume_running(state, pending, down), now, since);
}

int main(void)
{
    uint64_t since = 0;
    /* A normal session never re-arms. */
    for (uint64_t t = 0; t < 5000; t += 100)
        assert(!step(0, 1, 0, 0, t, &since));
    /* A completed power-down never re-arms. */
    for (uint64_t t = 5000; t < 9000; t += 100)
        assert(!step(1, 2, 1, t > 6000, t, &since));
    /* Each of the three power words blocks on its own. */
    for (uint64_t t = 9000; t < 12000; t += 100) {
        assert(!step(1, 3, 0, 0, t, &since));
        assert(!step(1, 1, 1, 0, t, &since));
        assert(!step(1, 1, 0, 1, t, &since));
    }
    /* Back to running: due only after an unbroken settle time. */
    assert(!step(1, 1, 0, 0, 20000, &since));
    assert(!step(1, 1, 0, 0, 20000 + RESUME_SETTLE_MS - 1, &since));
    assert(!step(1, 2, 1, 0, 20000 + RESUME_SETTLE_MS, &since));
    assert(!step(1, 1, 0, 0, 21000, &since));
    assert(step(1, 1, 0, 0, 21000 + RESUME_SETTLE_MS, &since));
    /* A clock that starts at zero still arms the timer. */
    since = 0;
    assert(!step(1, 1, 0, 0, 0, &since) && since);

    resume_words_t saved = {0};
    resume_save(0, 4, 5);
    for (uint32_t i = 0; i < RESUME_WORDS + 3u; ++i)
        resume_save(&saved, 0x40000000u + 4u * i, i);
    assert(saved.count == RESUME_WORDS);
    assert(saved.item[1].address == 0x40000004u && saved.item[1].word == 1u);
    puts("resume: ok");
    return 0;
}
