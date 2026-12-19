#ifndef Z63_ROUTES_H
#define Z63_ROUTES_H
/* Literal aliases avoid collisions across camera exFAT and emulator FAT. */
static int route_path(board_t *board, const char *path, char *out, size_t capacity)
{
    const char *name = NULL;
    if (board->drive != 'A' && board->drive != 'B') return 0;
#define ROUTE(key, file) if (equal(path, key)) name = "A:\\NikonRuntime\\" file
    ROUTE(TARGET_PORT_PATH, "ports\\Z6III-C201.PORT");
    ROUTE(Z63RT_DISABLE, "DISABLE");
    ROUTE(Z63RT_ROOT "autoload.txt", "autoload.txt");
    ROUTE(Z63RT_ROOT "TRACE.ON", "TRACE.ON");
    ROUTE(Z63RT_ROOT "BOOT.LOG", "BOOT.LOG");
#define MODULE(id, alias) ROUTE(Z63RT_ROOT "modules/" #id ".zmod", "modules\\" #id ".zmod");
#include "modules.def"
#undef MODULE
#undef ROUTE
    if (!name) return 0;
    for (size_t i = 0; i < capacity; i++) {
        out[i] = i ? name[i] : board->drive;
        if (!name[i]) return 1;
    }
    return 0;
}
#endif
