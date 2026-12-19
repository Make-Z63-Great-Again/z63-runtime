#ifndef Z63_WRITER_BRIDGE_H
#define Z63_WRITER_BRIDGE_H
#include <stdint.h>
/* Last 256 bytes of the port's reserved service page. */
typedef struct {
    uint32_t ready, busy;
    uintptr_t owner, end;
    void (*sample)(uintptr_t, uint32_t, int32_t);
    void (*matrix)(uintptr_t, uint8_t *, uint32_t, uint32_t);
    void (*close)(uintptr_t);
    uint32_t pending;
} writer_bridge_t;
#define BRIDGE ((writer_bridge_t *)0xa1659ff00ULL)
#define WRITER_READY 0x564f0131u
#define WRITER_SIGNATURE 0x401a800cULL
#endif
