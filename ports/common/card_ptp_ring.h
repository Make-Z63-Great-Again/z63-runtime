#ifndef Z63_CARD_PTP_RING_H
#define Z63_CARD_PTP_RING_H
#include <stdint.h>
typedef struct { uint32_t seq, level; char text[56]; } z63_ptp_log_entry_t;
static inline int z63_ptp_route_claims(uint16_t opcode, uint16_t first,
                                       uint16_t last, int active)
{
    return active && opcode >= first && opcode <= last;
}
static inline uint32_t z63_ptp_ring_read(const z63_ptp_log_entry_t *ring,
                                         uint32_t slots, uint32_t latest,
                                         uint32_t *cursor, void *out,
                                         uint32_t cap)
{
    if (!ring || !slots || !cursor || (!out && cap)) return 0;
    uint32_t first = latest > slots ? latest - slots : 0;
    if (*cursor < first) *cursor = first;
    uint32_t used = 0;
    uint8_t *dst = out;
    while (*cursor < latest && cap - used >= sizeof(*ring)) {
        const z63_ptp_log_entry_t *e = &ring[*cursor % slots];
        if (e->seq != *cursor) { *cursor = first; continue; }
        for (unsigned i = 0; i < sizeof(*e); ++i)
            dst[used + i] = ((const uint8_t *)e)[i];
        used += sizeof(*e);
        ++*cursor;
    }
    return used;
}
#endif
