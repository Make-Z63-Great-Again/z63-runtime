#ifndef Z63_CORE_SHA256_H
#define Z63_CORE_SHA256_H
/* Dependency-free, XIP-safe SHA-256. All state lives in the caller's ctx. */
#include <stddef.h>
#include <stdint.h>

#define Z63_SHA256_DIGEST_SIZE 32u

typedef struct z63_sha256_ctx {
    uint32_t h[8];
    uint8_t  buf[64];
    uint64_t total_len;
    uint32_t buf_len;
} z63_sha256_ctx_t;

void z63_sha256_init(z63_sha256_ctx_t *ctx);
void z63_sha256_update(z63_sha256_ctx_t *ctx, const void *data, size_t len);
void z63_sha256_final(z63_sha256_ctx_t *ctx, uint8_t out[Z63_SHA256_DIGEST_SIZE]);
void z63_sha256(const void *data, size_t len, uint8_t out[Z63_SHA256_DIGEST_SIZE]);

#endif
