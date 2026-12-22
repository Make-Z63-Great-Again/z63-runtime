#include <assert.h>
#include <string.h>
#include "ultra.h"
#include "z63rt_loader_abi.h"
#include "target_profile.h"

typedef struct { char drive; } board_t;
static int equal(const char *a, const char *b) { return !strcmp(a, b); }
#include "routes.h"

static uint32_t mounted(void *unused) { (void)unused; return 1; }

int main(void)
{
    const ultra_io_t io = {NULL, mounted};
    uint8_t app[32] = {0};
    ultra_boot_t boot = {
        .abi = 1, .bytes = 144, .loader_abi = 3, .io = &io, .application = app,
        .target = "P_236BBD", .control_address = 0x401ff000, .arena_address = 0x401a0000,
        .boot_drive = 'A', .payload_flags = 1
    };
    assert(!ultra_valid(NULL));
    board_t board;
    char path[160];
    for (char drive = 'A'; drive <= 'B'; drive++) {
        board.drive = drive;
        boot.boot_drive = drive;
        assert(ultra_valid(&boot));
        assert(!ultra_identity_valid(NULL));
        boot.target = "P_236BBD";
        memcpy(app, ultra_body, sizeof(app));
        assert(ultra_identity_valid(&boot));
        boot.target = "P_D78E4D";
        assert(!ultra_identity_valid(&boot));
        memcpy(app, ultra_full, sizeof(app));
        assert(ultra_identity_valid(&boot));
        app[31] ^= 1;
        assert(!ultra_identity_valid(&boot));
        assert(route_path(&board, TARGET_PORT_PATH, path, sizeof(path)));
        assert(path[0] == drive && !strcmp(path + 1, ":\\NikonRuntime\\ports\\Z6III-C201.PORT"));
#define MODULE(id, alias) \
        assert(route_path(&board, Z63RT_ROOT "modules/" #id ".zmod", path, sizeof(path))); \
        assert(path[0] == drive && !strcmp(path + 1, ":\\NikonRuntime\\modules\\" #id ".zmod"));
#include "modules.def"
#undef MODULE
        assert(!route_path(&board, "NikonRuntime/../BAD", path, sizeof(path)));
        assert(!route_path(&board, TARGET_PORT_PATH, path, 3));
    }
    board.drive = 'C';
    assert(!route_path(&board, TARGET_PORT_PATH, path, sizeof(path)));
    boot.boot_drive = 'C';
    assert(!ultra_valid(&boot));
    boot.boot_drive = 'B';
    boot.bytes = 143;
    assert(!ultra_valid(&boot));
    boot.bytes = 144;
    boot.bytes = 160; /* ABI 3 may extend its argument tail. */
    assert(ultra_valid(&boot));
    boot.control_address += 4096;
    assert(!ultra_valid(&boot));
    boot.control_address = ULTRA_CONTROL;
    boot.payload_flags = 0;
    assert(!ultra_valid(&boot));
    boot.payload_flags = 1;
    boot.io = NULL;
    assert(!ultra_valid(&boot));
    boot.io = &io;
    boot.abi = 2;
    assert(!ultra_valid(&boot));
    boot.abi = 1;
    boot.loader_abi = 4;
    assert(!ultra_valid(&boot));
    boot.loader_abi = 2;
    assert(!ultra_valid(&boot));
    return 0;
}
