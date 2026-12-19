#ifndef Z63_GRID_UNLOCK_H
#define Z63_GRID_UNLOCK_H

#include "zmod_abi.h"

#define Z63_GRID_CONFIG_PATH "NikonRuntime/data/grid_unlock/config.ini"
#define Z63_GRID_CAPS (ZMOD_CAP_LOG | ZMOD_CAP_CARD_FS | ZMOD_CAP_UI_MENU | ZMOD_CAP_RAM_TABLE)
#define Z63_GRID_COUNT 9u

typedef struct {
    uint32_t selections; /* Photo in bits 0..7, Video in bits 8..15. */
    uint32_t crc32;
} z63_grid_record_t;

static inline int z63_grid_is_stock(unsigned mode, uint32_t value)
{
    return mode < 2u && value < Z63_GRID_COUNT &&
           ((mode ? 0x16fu : 0x0d3u) & (1u << value)) != 0;
}

static inline uint32_t z63_grid_crc(uint32_t selections)
{
    uint32_t crc = ~selections;
    for (unsigned bit = 0; bit < 32; ++bit)
        crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    return ~crc;
}

static inline int z63_grid_valid(const z63_grid_record_t *record)
{
    return (record->selections & 0xffu) < Z63_GRID_COUNT &&
           (record->selections >> 8) < Z63_GRID_COUNT &&
           record->crc32 == z63_grid_crc(record->selections);
}

int z63_grid_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx);
#endif
