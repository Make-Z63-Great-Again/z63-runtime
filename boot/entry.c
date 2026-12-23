/* C2.01 card entry for Z63-Ultra-Loader ABI 3. */
#include "z63rt_loader_abi.h"
#include "z63_mem.h"
#include "orchestrator.h"
#include "target_profile.h"
#include "ultra.h"

#define CAVE 0x401fd000ULL
#define STARTUP TARGET_STARTUP
#define POOL TARGET_POOL
#define ALIAS_DELTA TARGET_ALIAS_DELTA
#define SLOT_SIZE TARGET_SLOT_SIZE
#define MODULE_SLOTS TARGET_MODULE_SLOTS
/* Keep both ends of the verified DDR reservation fixed. */
#define PORT_CAP (2 * SLOT_SIZE)
#define MODULE_BASE (POOL + SLOT_SIZE + PORT_CAP)
#define MODULE_POOL_SIZE (TARGET_MODULE_POOL_SIZE - (PORT_CAP - SLOT_SIZE))
_Static_assert(TARGET_MODULE_POOL_SIZE > PORT_CAP - SLOT_SIZE, "empty module pool");
_Static_assert(MODULE_SLOTS * sizeof(z63_module_instance_t) <= TARGET_MODULE_STATE_SIZE,
               "module metadata exceeds reserved session pages");
#define POOL_END (MODULE_BASE + MODULE_POOL_SIZE)
#define POOL_TABLE TARGET_POOL_TABLE
#define POOL_ALIAS_TABLE TARGET_POOL_ALIAS_TABLE

#define FILE_BUF TARGET_FILE_BUF
#define FILE_CAP TARGET_FILE_CAP
#define READ_CHUNK 0x10000u

_Static_assert(POOL_END + ALIAS_DELTA <= TARGET_POOL_ALIAS_LIMIT, "image pool exceeds reserved RAM");
_Static_assert(FILE_BUF + FILE_CAP <= POOL_TABLE, "file staging overlaps tables");
#define STATE TARGET_STATE
#define MODULE_STATE TARGET_MODULE_STATE

#define CARD_OPEN ((int32_t (*)(const char *, uint32_t, uint32_t))TARGET_CARD_OPEN)
#define CARD_CLOSE ((int32_t (*)(int32_t))TARGET_CARD_CLOSE)
#define CARD_READ ((int32_t (*)(int32_t, void *, uint32_t, uint32_t *))TARGET_CARD_READ)
#define CARD_SEEK ((int32_t (*)(int32_t, int32_t, uint32_t, uint32_t *))TARGET_CARD_SEEK)

#define PA_MASK 0x0000fffffffff000ULL
#define PXN (1ULL << 53)
#define UXN (1ULL << 54)
#define AP_RO (2ULL << 6)
#define AP_MASK (3ULL << 6)

typedef struct {
    uint64_t magic;
    int32_t boot_rc;
    uint32_t maps, hello;
    uint64_t ttbr, loader_pte;
    uint64_t image_pte[3][3];
    uint64_t pool_alias_pte;
    int32_t disabled, activated;
    uint32_t boot_bytes, port_bytes;
    z63rt_session_t session;
    z63rt_loader_t loader;
    volatile uint64_t *table;
    char drive;
    unsigned char short_names;
    uint32_t boot_state;
    uint32_t phase;
    int32_t startup_task; /* survives a new card probe */
    uint32_t ui_ticks, ui_wait_ms, wake_event;
    uint32_t worker_running;
    uint64_t worker_ms;
    uint32_t event_magic, event_mask;
    _Alignas(512) uint8_t rx[2048];
} board_t;

_Static_assert(sizeof(board_t) <= 4096, "board state must fit the reserved page");
#define BOARD ((volatile board_t *)STATE)

_Static_assert(offsetof(board_t, drive) == 392, "PTP drive offset");

static uint64_t ttbr0(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0,ttbr0_el1" : "=r"(value));
    return value & PA_MASK;
}

static uint64_t descriptor(uintptr_t address)
{
    volatile const uint64_t *table = (const uint64_t *)ttbr0();
    for (unsigned level = 1; level <= 3; ++level) {
        uint64_t entry = table[(address >> (39 - 9 * level)) & 511u];
        if (!(entry & 1) || level == 3 || !(entry & 2))
            return entry;
        table = (const uint64_t *)(entry & PA_MASK);
    }
    return 0;
}

static uint64_t l2_entry(uintptr_t address)
{
    volatile const uint64_t *l1 = (const uint64_t *)ttbr0();
    uint64_t parent = l1[(address >> 30) & 511u];
    if ((parent & 3u) != 3u)
        return 0;
    volatile const uint64_t *l2 = (const uint64_t *)(parent & PA_MASK);
    return l2[(address >> 21) & 511u];
}

static int pool_is_split(void)
{
    return l2_entry(POOL) == (POOL_TABLE | 3u) &&
           l2_entry(POOL + ALIAS_DELTA) == (POOL_ALIAS_TABLE | 3u);
}

static void clean(uintptr_t address, size_t size)
{
    uintptr_t end = address + size;
    for (address &= ~(uintptr_t)63; address < end; address += 64)
        __asm__ volatile("dc cvac,%0" :: "r"(address) : "memory");
    __asm__ volatile("dsb ish" ::: "memory");
}

static void flush_translation(void)
{
    __asm__ volatile("dsb ishst\n tlbi vmalle1is\n dsb ish\n isb" ::: "memory");
}

static void sync_code(uintptr_t address, size_t size)
{
    clean(address, size);
    __asm__ volatile("ic ialluis\n dsb ish\n isb" ::: "memory");
}

static int split_block(uintptr_t address, uint64_t original, uintptr_t table_address,
                       uintptr_t first, uintptr_t end, uint64_t clear, uint64_t set)
{
    volatile const uint64_t *l1 = (const uint64_t *)ttbr0();
    uint64_t parent = l1[(address >> 30) & 511];
    if ((parent & 3) != 3)
        return 0;
    volatile uint64_t *l2 = (uint64_t *)(parent & PA_MASK);
    volatile uint64_t *block = &l2[(address >> 21) & 511];
    if (*block != original)
        return 0;
    volatile uint64_t *pages = (uint64_t *)table_address;
    for (unsigned i = 0; i < 512; ++i) {
        uintptr_t page = address + i * Z63RT_PAGE;
        uint64_t entry = (original + i * Z63RT_PAGE) | 2u;
        pages[i] = page >= first && page < end ? (entry & ~clear) | set : entry;
    }
    clean(table_address, Z63RT_PAGE);
    /* Live 2MB blocks contain active Nikon code/stacks on other CPU cores.
     * The L3 table preserves identical mappings for all non-target pages and
     * is cleaned before publication, so replace the L2 descriptor directly
     * without an unmapped window that would fault CPUs 0-2. */
    uint64_t interrupt_mask;
    uint64_t replacement = table_address | 3;
    __asm__ volatile(
        "mrs %0, daif\n"
        "msr daifset, #15\n"
        "isb\n"
        "str %2, [%1]\n"
        "dc cvac, %1\n"
        "dsb ishst\n"
        "tlbi vmalle1is\n"
        "dsb ish\n"
        "isb\n"
        "msr daif, %0\n"
        : "=&r"(interrupt_mask) : "r"(block), "r"(replacement) : "memory");
    return 1;
}

static z63_status_t protect(void *ctx, uintptr_t address, size_t size, uint32_t flags);

static int prepare_pages(board_t *board)
{
    uintptr_t alias = POOL + ALIAS_DELTA;
    if (pool_is_split()) {
        board->table = (uint64_t *)POOL_TABLE;
        if (protect(board, POOL, POOL_END - POOL, 6u) != Z63_OK) {
            board->table = NULL;
            return 0;
        }
        board->pool_alias_pte = descriptor(alias);
        return 1;
    }
    if (descriptor(POOL) != TARGET_POOL_DESCRIPTOR ||
        !split_block(alias, TARGET_POOL_ALIAS_DESCRIPTOR, POOL_ALIAS_TABLE,
                     alias, POOL_END + ALIAS_DELTA, 0, AP_RO | PXN | UXN) ||
        !split_block(POOL, TARGET_POOL_DESCRIPTOR, POOL_TABLE,
                     POOL, POOL_END, AP_MASK, PXN | UXN))
        return 0;
    board->table = (uint64_t *)POOL_TABLE;
    board->pool_alias_pte = descriptor(alias);
    return 1;
}

static int pool_range(uintptr_t address, size_t size)
{
    return address >= POOL && address < POOL_END && size && size <= POOL_END - address;
}

static int check_mapping(void *ctx, uintptr_t address, size_t size, uint32_t flags)
{
    (void)ctx;
    if (!pool_range(address, size))
        return 0;
    uintptr_t end = address + size;
    for (address &= ~(uintptr_t)(Z63RT_PAGE - 1); address < end; address += Z63RT_PAGE) {
        uint64_t entry = descriptor(address);
        uint64_t alias = descriptor(address + ALIAS_DELTA);
        if ((alias & (PA_MASK | AP_RO | PXN | UXN | 3)) !=
            ((address + ALIAS_DELTA) | AP_RO | PXN | UXN | 3) ||
            (entry & (PA_MASK | 3)) != ((address + ALIAS_DELTA) | 3) ||
            !(entry & UXN) || !!(entry & AP_RO) != !(flags & 2) ||
            !(entry & PXN) != !!(flags & 1))
            return 0;
    }
    return 1;
}

static z63_status_t protect(void *ctx, uintptr_t address, size_t size, uint32_t flags)
{
    board_t *board = ctx;
    if (!board->table || !pool_range(address, size) || (flags != 4 && flags != 5 && flags != 6))
        return Z63_ERR_DENIED;
    size_t first = (address - POOL) / Z63RT_PAGE;
    size_t last = (address + size - 1 - POOL) / Z63RT_PAGE;
    volatile uint64_t *pages = board->table;
    for (size_t i = first; i <= last; ++i)
        pages[i] = 0;
    clean((uintptr_t)&pages[first], (last - first + 1) * sizeof(*pages));
    flush_translation();
    for (size_t i = first; i <= last; ++i) {
        uint64_t entry = (POOL + ALIAS_DELTA + i * Z63RT_PAGE) | 0x70f | UXN;
        if (flags != 6)
            entry |= AP_RO;
        if (flags != 5)
            entry |= PXN;
        pages[i] = entry;
    }
    clean((uintptr_t)&pages[first], (last - first + 1) * sizeof(*pages));
    flush_translation();
    unsigned slot = address >= MODULE_BASE ? 2 : address >= POOL + SLOT_SIZE ? 1 : 0;
    if (slot < sizeof(board->image_pte) / sizeof(*board->image_pte))
        board->image_pte[slot][flags - 4] = pages[first];
    return Z63_OK;
}

static uintptr_t map_image(void *ctx, z63rt_image_kind_t kind, const uint8_t *data,
                           const z63rt_image_t *image)
{
    board_t *board = ctx;
    uintptr_t base = POOL + kind * SLOT_SIZE;
    size_t size = image->rodata.offset + image->rodata.size;
    size_t capacity = kind == Z63RT_PORT_IMAGE ? PORT_CAP : SLOT_SIZE;
    if (size > capacity || (!board->table && !prepare_pages(board)))
        return 0;
    if (!check_mapping(ctx, base, capacity, 6))
        return 0;
    memcpy((void *)base, data, size);
    sync_code(base, size);
    if (protect(ctx, base, image->text.size, 5) != Z63_OK ||
        protect(ctx, base + image->rodata.offset, image->rodata.size, 4) != Z63_OK)
        return 0;
    ++board->maps;
    return base;
}

#include "card_io.h"

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

#include "routes.h"

static int probe_file(board_t *b, const char *path)
{
    char name[160];
    if (!route_path(b, path, name, sizeof(name))) return Z63_ERR_INVALID;
    int32_t fd = CARD_OPEN(name, 0, 0);
    if (fd >= 0) return CARD_CLOSE(fd) == 0 ? 1 : Z63_ERR_IO;
    return (uint32_t)fd == 0x80000010u || (uint32_t)fd == 0x80001001u ? 0 : Z63_ERR_IO;
}

static int exists(void *ctx, const char *path)
{
    board_t *board = ctx;
    if (equal(path, Z63RT_DISABLE))
        return board->disabled = probe_file(board, Z63RT_DISABLE);
    if (equal(path, Z63RT_ACTIVATE))
        return board->activated = board->drive ? probe_file(board, path) : 0;
    if (equal(path, Z63RT_ROOT "autoload.txt"))
        return board->activated = board->drive ? probe_file(board, path) : 0;
    return Z63_ERR_UNSUPPORTED;
}

static z63_status_t read_once(void *ctx, const char *path, void *out, size_t cap, size_t *length)
{
    board_t *board = ctx;
    char expanded[160];
    const char *name = expanded;
    if (!route_path(board, path, expanded, sizeof(expanded)))
        return Z63_ERR_UNSUPPORTED;
    int32_t fd = CARD_OPEN(name, 0, 0);
    if (fd < 0)
        return Z63_ERR_IO;
    uint32_t size = UINT32_MAX, start = UINT32_MAX, got = 0;
    CARD_SEEK(fd, 0, Z63_SEEK_END, &size);
    CARD_SEEK(fd, 0, Z63_SEEK_SET, &start);
    int32_t rc = size == UINT32_MAX || size > cap || start != 0;
    while (!rc && got < size) {
        uint32_t chunk = size - got;
        uint32_t count = 0;
        if (chunk > READ_CHUNK)
            chunk = READ_CHUNK;
        rc = card_receive(fd, (uint8_t *)out + got, chunk, &count) || count != chunk;
        if (!rc)
            got += count;
    }
    if (CARD_CLOSE(fd) || rc || got != size)
        return Z63_ERR_IO;
    *length = got;
    if (equal(path, TARGET_PORT_PATH)) board->port_bytes = got;
    return Z63_OK;
}

static z63_status_t read_file(void *ctx, const char *path, void *out, size_t cap, size_t *length)
{
    z63_status_t status = read_once(ctx,path,out,cap,length);
#if TARGET_STARTUP == 0x40d66ef0
    /* BOOT is already mapped. Retry only the Port read on the pinned drive. */
    if (status == Z63_ERR_IO && equal(path,TARGET_PORT_PATH)) {
        for (unsigned i=0; i<3 && status==Z63_ERR_IO; ++i) {
            if (((int32_t (*)(uint32_t))0x4018ddc8ULL)(250)) break;
            status=read_once(ctx,path,out,cap,length);
        }
    }
#endif
    return status;
}

/* Check both pages in the C2.01 RX reservation, independent of the
 * Loader build and occupied byte count. The next page is control data. */
_Static_assert(CAVE + 2 * Z63RT_PAGE == ULTRA_CONTROL, "Loader layout");
static int loader_ok(void *ctx)
{
    board_t *board = ctx;
    for (uintptr_t page = CAVE; page < ULTRA_CONTROL; page += Z63RT_PAGE) {
        uint64_t entry = descriptor(page);
        if (!(entry & 1) || !(entry & AP_RO) || (entry & PXN))
            return 0;
        if (CAVE < 0x40200000ULL) {
            uint64_t pa = entry & PA_MASK;
            uint64_t expected = (entry & 2) ? page : (page & ~0x1fffffULL);
            if (pa >= 0x40200000ULL || pa != expected)
                return 0;
        }
        board->loader_pte = entry;
    }
    return 1;
}

static int ready(void *ctx, z63rt_identity_t *identity)
{
    (void)ctx;
    static const uint32_t expected[] = {
        0xd10543ffu, 0xd10503ffu, 0xd10543ffu, 0xd10543ffu, 0xd10503ffu, 0xd10543ffu
    };
    static const uintptr_t services[] = {
        TARGET_CARD_OPEN, TARGET_CARD_CLOSE, TARGET_CARD_READ,
        TARGET_CARD_WRITE, TARGET_CARD_REMOVE, TARGET_CARD_SEEK
    };
    if (*(volatile const uint32_t *)STARTUP != TARGET_STARTUP_WORD)
        return 0;
    for (unsigned i = 0; i < sizeof(services) / sizeof(*services); ++i) {
        if (*(volatile const uint32_t *)services[i] != expected[i])
            return 0;
    }
    *identity = (z63rt_identity_t)TARGET_IDENTITY;
    return 1;
}

static z63_status_t log_ram(uint32_t level, const char *tag, const char *message)
{
    if (level == 1 && equal(tag, "runtime")) BOARD->phase = equal(message,"modules") ? 2u : 1u;
    if (level == 1 && equal(tag, "orchestrator") &&
        memcmp(message, "module loaded ok: ", 18) == 0)
        BOARD->hello = 1;
    return Z63_OK;
}

#define BOARD_MAGIC 0x334d31545233365aULL

static void run_runtime(const ultra_boot_t *boot)
{
    static const z63rt_identity_t target = TARGET_IDENTITY;
    board_t *board = (board_t *)STATE;
    memset(board, 0, sizeof(*board));
    board->drive = (char)boot->boot_drive;
    board->boot_bytes = boot->image_bytes;
    board->ttbr = ttbr0();
    board->pool_alias_pte = descriptor(POOL + ALIAS_DELTA);
    board->disabled = board->activated = Z63_ERR_UNSUPPORTED;
    board->boot_rc = Z63_ERR_UNSUPPORTED;

    board->loader = (z63rt_loader_t){
        .abi = Z63RT_LOADER_ABI, .size = sizeof(z63rt_loader_t), .ctx = board,
        .port_path = TARGET_PORT_PATH, .expected_identity = &target,
        .measure_ready = ready, .exists = exists, .read = read_file,
        .map_image = map_image,
        .check_mapping = check_mapping, .check_loader = loader_ok,
        .protect = protect, .log_write = log_ram,
        .module_stack_available = 16384, .file = (uint8_t *)FILE_BUF,
        .file_cap = FILE_CAP, .module_image = (uint8_t *)MODULE_BASE,
        .module_cap = SLOT_SIZE, .module_slots = MODULE_SLOTS,
        .module_state = (void *)MODULE_STATE, .module_state_capacity = TARGET_MODULE_STATE_SIZE,
        .module_pool_size = MODULE_POOL_SIZE
    };
    if (!loader_ok(board) || !ready(board, &board->loader.identity) ||
        memcmp(&board->loader.identity, &target, sizeof(target)) ||
        exists(board, Z63RT_DISABLE) != 0) return;
    board->boot_rc = Z63_ERR_INVALID;
    if (exists(board, Z63RT_ROOT "autoload.txt") != 1 &&
        exists(board, Z63RT_ACTIVATE) != 1) return;
    board->session.boot_in_progress = 1;
    z63_status_t status = z63rt_runtime_start(&board->loader, &board->session);
    board->session.boot_in_progress = 0;
    __atomic_store_n(&board->boot_rc, status, __ATOMIC_RELEASE);
    __atomic_store_n(&board->magic, BOARD_MAGIC, __ATOMIC_RELEASE);
}

static void startup_trace(void)
{
    board_t *b = (board_t *)STATE;
    char name[160];
    if (!b->drive || b->disabled != 0 || probe_file(b, Z63RT_ROOT "TRACE.ON") != 1 ||
        !route_path(b, Z63RT_ROOT "BOOT.LOG", name, sizeof(name)))
        return;
    static const char labels[] = "rc drive disabled maps phase image port loaded failed";
    const uint32_t values[] = {
                               (uint32_t)b->boot_rc,
                               (unsigned char)b->drive,
                               (uint32_t)b->disabled,
                               b->maps,
                               b->phase,
                               b->boot_bytes,
                               b->port_bytes,
                               b->session.modules_loaded,
                               b->session.modules_failed};
    /* Keep the seven preceding records, newest first. read_once uses rx
     * as its bounce buffer, so read before formatting the new record. */
    uint8_t prior[sizeof(b->rx)];
    size_t length = 0;
    if (read_once(b, Z63RT_ROOT "BOOT.LOG", prior, sizeof(prior), &length) != Z63_OK)
        length = 0;
    unsigned n = 0;
    memcpy(b->rx, labels, sizeof(labels) - 1);
    n = sizeof(labels) - 1;
    for (unsigned i = 0; i < sizeof(values) / sizeof(*values); ++i) {
        b->rx[n++] = i ? ' ' : '\n';
        for (int shift = 28; shift >= 0; shift -= 4)
            b->rx[n++] = "0123456789abcdef"[(values[i] >> shift) & 15];
    }
    b->rx[n++] = '\n';
    const size_t header = sizeof(labels), row = 9 * (sizeof(values) / sizeof(*values));
    if (length >= header && !memcmp(prior, labels, header - 1) && prior[header - 1] == '\n') {
        for (size_t pos = header; pos + row <= length && pos < header + 7 * row; pos += row) {
            if (prior[pos + row - 1] != '\n' || n + row > sizeof(b->rx)) break;
            memcpy(b->rx + n, prior + pos, row);
            n += row;
        }
    }
    int32_t fd = CARD_OPEN(name, 0x301, 0);
    if (fd < 0)
        return;
    uint32_t written = 0;
    clean((uintptr_t)b->rx, n);
    (void)((int32_t (*)(int32_t, const void *, uint32_t, uint32_t *))TARGET_CARD_WRITE)(
        fd, b->rx, n, &written);
    (void)CARD_CLOSE(fd);
}

static int mounted(const ultra_boot_t *boot)
{
    const volatile uint32_t *gate = (const volatile uint32_t *)(boot->control_address + 4);
    return boot->io->mount_state(boot->io->context) == 1 && !(*gate & 4u);
}

static int stock_pages(void)
{
    if (*(volatile const uint32_t *)STARTUP != TARGET_STARTUP_WORD)
        return 0;
    if (descriptor(POOL) == TARGET_POOL_DESCRIPTOR &&
        descriptor(POOL + ALIAS_DELTA) == TARGET_POOL_ALIAS_DESCRIPTOR)
        return 1;
    return pool_is_split();
}

/* C2.01: never start mapping while shutdown is pending. The Loader handles
 * card selection. Check the UI here because only Z63RT needs My Menu. */
static int power_on(void)
{
    const uintptr_t state = 0xa035cef28ULL;
    return (descriptor(state) & 1u) && *(volatile const uint32_t *)state == 1u &&
           !*(volatile const uint32_t *)(state + 24u) &&
           !*(volatile const uint8_t *)(state + 13u);
}

static int menu_ready(void)
{
    const uintptr_t page = 0xa0291a7f0ULL, desc = 0xa028cd750ULL;
    return (descriptor(page) & 1u) && (descriptor(desc) & 1u) &&
           *(volatile const uint32_t *)page == 0x03f70002u &&
           *(volatile const uintptr_t *)(page + 0x50u) == desc &&
           *(volatile const uint32_t *)desc == 0x80001002u &&
           *(volatile const uint16_t *)(desc + 0x20u) == 24u;
}

#ifdef Z63_ENTRY_DIAG
/* Use stack storage only. The runtime pool may not be available yet. */
static void mark(const ultra_boot_t *boot, const char *stage, unsigned polls)
{
    if (!mounted(boot) || !power_on()) return;
    char name[] = "A:\\FENESTRA\\ENTRY.LOG";
    name[0] = (char)boot->boot_drive;
    uint8_t buf[64] __attribute__((aligned(64))) = {0};
    unsigned n = 0;
    while (*stage && n < 48) buf[n++] = (uint8_t)*stage++;
    buf[n++] = ' ';
    buf[n++] = (uint8_t)boot->boot_drive;
    buf[n++] = ' ';
    buf[n++] = (uint8_t)('0' + polls / 100u);
    buf[n++] = (uint8_t)('0' + polls / 10u % 10u);
    buf[n++] = (uint8_t)('0' + polls % 10u);
    buf[n++] = '\n';
    int32_t fd = CARD_OPEN(name, 0x301, 0);
    if (fd < 0) return;
    uint32_t written = 0;
    clean((uintptr_t)buf, n);
    (void)((int32_t (*)(int32_t, const void *, uint32_t, uint32_t *))TARGET_CARD_WRITE)(
        fd, buf, n, &written);
    (void)CARD_CLOSE(fd);
}
#else
#define mark(boot, stage, polls) ((void)0)
#endif

/* The loader supplies the worker. Never save the borrowed boot pointer. */
void entry(const ultra_boot_t *boot)
{
    if (!ultra_valid(boot) || !ultra_identity_valid(boot)) return;
    unsigned polls = 0;
    for (;;) {
        if (!mounted(boot) || !power_on()) return;
        if (stock_pages() && menu_ready()) break;
        if (polls == 100u) {
            if (!stock_pages()) {
                mark(boot, "PAGES", polls);
                return;
            }
            /* The Port can retry menu publication. Do not block other plugins. */
            break;
        }
        if (!polls) mark(boot, "WAIT", polls);
        if (((int32_t (*)(uint32_t))0x4018ddc8ULL)(20u)) {
            mark(boot, "DELAY_ERR", polls);
            return;
        }
        ++polls;
    }
    mark(boot, "RUN", polls);
    if (!mounted(boot) || !power_on() || !stock_pages()) return;
    run_runtime(boot);
    if (mounted(boot) && power_on()) {
        startup_trace();
        mark(boot, "RETURN", polls);
    }
}
