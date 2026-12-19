#ifndef Z63_QR_SCAN_H
#define Z63_QR_SCAN_H
#include "zmod_abi.h"
/* Bounded host/decoder entry, also used by the resident polling callback.
 * Luma is scratch and is modified in place. Serialized with menu events. Returns 1 on decode, 0 on no code/invalid image. */
int qr_scan_decode(uint8_t *luma, uint32_t w, uint32_t h, char *out, size_t capacity);
int qr_scan_entry(const z63_api_t *, const z63_mod_ctx_t *);
#endif
