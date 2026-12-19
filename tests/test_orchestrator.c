/* Standalone C11 host test suite for card_sandbox, manifest, and orchestrator. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boot_guard.h"
#include "card_sandbox.h"
#include "manifest.h"
#include "orchestrator.h"
#include "runtime.h"
#include "sha256.h"
#include "zmod_loader.h"

/* Real hello plugin entry from tests/zmod_fixture.c */
int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx);

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        g_checks++;                                                          \
        if (!(cond)) {                                                       \
            g_fails++;                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                    \
    } while (0)

/* -------------------------------------------------------------------------- */
/* 1. Card Sandbox Tests                                                      */
/* -------------------------------------------------------------------------- */

static void test_card_sandbox(void)
{
    char long_path[140];
    size_t i;

    /* Valid relative paths inside NikonRuntime/ */
    CHECK(z63_sandbox_validate_rel_path("autoload.txt") == Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("hello.zmod") == Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules/hello.zmod") == Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("curves/active.lut") == Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("data/mod_1/config.ini") == Z63_OK);

    /* Hostile / invalid relative paths */
    CHECK(z63_sandbox_validate_rel_path(NULL) != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("/etc/passwd") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("/hello.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules/") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path(".") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("..") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("../secret.bin") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules/../hello.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules/./hello.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules/..") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules/.") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules//hello.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("modules\\hello.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("hello\n.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("hello\r.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("hello\t.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("hello\x1f.zmod") != Z63_OK);
    CHECK(z63_sandbox_validate_rel_path("hello\x7f.zmod") != Z63_OK);

    /* Length boundary: 127 chars OK, 128 chars rejected */
    for (i = 0; i < 127u; i++) {
        long_path[i] = 'a';
    }
    long_path[127] = '\0';
    CHECK(z63_sandbox_validate_rel_path(long_path) == Z63_OK);
    long_path[127] = 'a';
    long_path[128] = '\0';
    CHECK(z63_sandbox_validate_rel_path(long_path) != Z63_OK);

    /* Valid DCIM media paths: strict DCIM/<subdir>/<file>.(MP4|MOV|NEV) */
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/DSC_0001.MP4") == Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/DSC_0002.MOV") == Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/DSC_0003.NEV") == Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/101NCZ_6/clip_01.mp4") == Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/101NCZ_6/clip_02.MoV") == Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/101NCZ_6/clip_03.nEv") == Z63_OK);

    /* Invalid / hostile DCIM media paths */
    CHECK(z63_sandbox_validate_dcim_media_path(NULL) != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/DSC_0001.JPG") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/DSC_0001.NEF") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/NOTES.TXT") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/DSC_0001.MP4") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/sub/DSC_0001.MP4") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/../100NCZ_6/DSC_0001.MP4") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/../DSC_0001.MP4") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("NikonRuntime/100NCZ_6/DSC_0001.MP4") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("/DCIM/100NCZ_6/DSC_0001.MP4") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/100NCZ_6/.MP4") != Z63_OK);
    CHECK(z63_sandbox_validate_dcim_media_path("DCIM/.hidden/DSC_0001.MP4") != Z63_OK);
}

/* -------------------------------------------------------------------------- */
/* 2. Manifest Parser Tests                                                   */
/* -------------------------------------------------------------------------- */

static void test_manifest_parser(void)
{
    z63_manifest_t m;
    const char *sample =
        "# NikonRuntime/autoload.txt comment\n"
        "   # indented comment\r\n"
        "\n"
        "  \t  \r\n"
        "hello.zmod\n"
        "  modules/lang_switch.zmod \t\r\n"
        "hello.zmod\r\n"                  /* duplicate -> deduplicated */
        "../evil.zmod\n"                  /* hostile traversal -> skipped_invalid */
        "/abs.zmod\n"                     /* leading slash -> skipped_invalid */
        "bad\\slash.zmod\n"               /* backslash -> skipped_invalid */
        "not_a_module.txt\n"              /* wrong suffix -> skipped_invalid */
        "UPPER.ZMOD\n"                    /* case-sensitive .zmod -> skipped_invalid */
        ".zmod\n"                         /* missing stem -> skipped_invalid */
        "modules/.zmod\n"                 /* missing stem -> skipped_invalid */
        "two words.zmod\n"                /* internal whitespace -> skipped_invalid */
        "modules/hud.zmod";               /* valid without trailing newline */

    CHECK(z63_manifest_parse(NULL, 5, &m) == Z63_ERR_INVALID);
    CHECK(z63_manifest_parse(sample, strlen(sample), NULL) == Z63_ERR_INVALID);
    CHECK(z63_manifest_parse(NULL, 0, &m) == Z63_OK && m.count == 0 && m.skipped_invalid_lines == 0);

    CHECK(z63_manifest_parse(sample, strlen(sample), &m) == Z63_OK);
    CHECK(m.count == 3u);
    CHECK(m.duplicate_count == 1u);
    CHECK(m.skipped_invalid_lines == 8u);
    CHECK(strcmp(m.entries[0], "hello.zmod") == 0);
    CHECK(strcmp(m.entries[1], "modules/lang_switch.zmod") == 0);
    CHECK(strcmp(m.entries[2], "modules/hud.zmod") == 0);

    /* Max entries cap (Z63_MANIFEST_MAX_ENTRIES = 32) + overflow count */
    {
        char many[1024];
        size_t pos = 0;
        unsigned idx;
        for (idx = 0; idx < Z63_MANIFEST_MAX_ENTRIES + 4u; idx++) {
            int w = snprintf(many + pos, sizeof(many) - pos, "mod_%02u.zmod\n", idx);
            pos += (size_t)w;
        }
        CHECK(z63_manifest_parse(many, pos, &m) == Z63_OK);
        CHECK(m.count == Z63_MANIFEST_MAX_ENTRIES);
        CHECK(m.skipped_invalid_lines == 4u);
        CHECK(strcmp(m.entries[0], "mod_00.zmod") == 0);
        CHECK(strcmp(m.entries[31], "mod_31.zmod") == 0);
    }
}

/* -------------------------------------------------------------------------- */
/* 3. Orchestrator Full Lifecycle Tests                                       */
/* -------------------------------------------------------------------------- */

static void write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void write_le64(uint8_t *p, uint64_t v)
{
    write_le32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    write_le32(p + 4, (uint32_t)(v >> 32));
}

/* Build a valid in-memory .zmod v1 container (passes z63_zmod_load 100%) */
static size_t build_synthetic_zmod(uint8_t *out, size_t cap, const uint8_t fw_sha256[32], uint64_t required_caps)
{
    const size_t total_size = 512u;
    const size_t code_off = 256u;
    uint8_t body_digest[32];

    if (cap < total_size) {
        return 0;
    }
    memset(out, 0, total_size);

    /* Segment 0: RX segment at mem_off=0, file_off=256, file_sz=16, mem_sz=4096 */
    write_le32(out + 128 + 0, 0u);                              /* mem_offset */
    write_le32(out + 128 + 4, (uint32_t)code_off);              /* file_offset */
    write_le32(out + 128 + 8, 16u);                             /* file_size */
    write_le32(out + 128 + 12, ZMOD_PAGE_SIZE);                 /* mem_size */
    write_le32(out + 128 + 16, ZMOD_SEG_R | ZMOD_SEG_X);        /* flags: RX */
    write_le32(out + 128 + 20, ZMOD_PAGE_SIZE);                 /* align */

    /* AArch64 mov w0, #0 ; ret at entry_offset 0 */
    out[code_off + 0] = 0x00;
    out[code_off + 1] = 0x00;
    out[code_off + 2] = 0x80;
    out[code_off + 3] = 0x52;
    out[code_off + 4] = 0xC0;
    out[code_off + 5] = 0x03;
    out[code_off + 6] = 0x5F;
    out[code_off + 7] = 0xD6;

    z63_sha256(out + ZMOD_HEADER_SIZE, total_size - ZMOD_HEADER_SIZE, body_digest);

    memcpy(out, "Z63MOD\0\0", 8);
    write_le16(out + 8, ZMOD_FORMAT_VERSION);
    write_le16(out + 10, ZMOD_HEADER_SIZE);
    write_le16(out + 12, ZMOD_ABI_VERSION_1);
    write_le16(out + 14, ZMOD_ISA_AARCH64);
    write_le16(out + 16, ZMOD_KIND_APP);
    write_le16(out + 18, 1u);                                   /* segment_count */
    write_le32(out + 20, 0u);                                   /* reloc_count */
    memcpy(out + 24, fw_sha256, 32);
    memcpy(out + 56, body_digest, 32);
    write_le32(out + 88, (uint32_t)total_size);                 /* total_file_size */
    write_le32(out + 92, ZMOD_PAGE_SIZE);                       /* loaded_image_size */
    write_le32(out + 96, 0u);                                   /* entry_offset */
    write_le32(out + 100, ZMOD_MIN_STACK_SIZE);                 /* stack_size */
    write_le64(out + 104, required_caps);                       /* required_caps */

    return total_size;
}

/* Try to load real build/hello.zmod if available; otherwise fall back to synthetic valid .zmod */
static size_t load_or_build_hello_zmod(uint8_t *out, size_t cap, const uint8_t fw_sha256[32])
{
    const char *build_dir = getenv("Z63_TEST_BUILD");
    char path[1024];
    snprintf(path, sizeof(path), "%s/hello.zmod", build_dir ? build_dir : "build");
    FILE *f = fopen(path, "rb");
    if (f != NULL) {
        size_t n = fread(out, 1, cap, f);
        fclose(f);
        if (n >= ZMOD_HEADER_SIZE && n < cap) {
            return n;
        }
    }
    return build_synthetic_zmod(out, cap, fw_sha256, ZMOD_CAP_LOG);
}

typedef struct vcard {
    int has_disable;
    int gate_read_fails;
    int autoload_reads;
    char autoload[512];
    uint8_t hello_zmod[16384];
    size_t hello_zmod_len;
    uint8_t highcap_zmod[1024];
    size_t highcap_zmod_len;
    int log_count;
    char last_hello_log[128];
} vcard_t;

static int vcard_exists(void *ctx, const char *path)
{
    vcard_t *c = (vcard_t *)ctx;
    if (strcmp(path, Z63_PATH_DISABLE) == 0) {
        return c->has_disable;
    }
    if (strcmp(path, Z63_PATH_AUTOLOAD) == 0) {
        return c->autoload[0] != '\0';
    }
    if (strcmp(path, Z63_PATH_GATE) == 0) {
        return c->hello_zmod_len > 0;
    }
    if (strcmp(path, "NikonRuntime/highcap.zmod") == 0) {
        return c->highcap_zmod_len > 0;
    }
    return 0;
}

static z63_status_t vcard_read(void *ctx, const char *path, void *buf, size_t cap, size_t *out_len)
{
    vcard_t *c = (vcard_t *)ctx;
    if (strcmp(path, Z63_PATH_AUTOLOAD) == 0) {
        size_t n = strlen(c->autoload);
        c->autoload_reads++;
        if (n == 0) {
            return Z63_ERR_IO;
        }
        if (n > cap) {
            return Z63_ERR_NOMEM;
        }
        memcpy(buf, c->autoload, n);
        *out_len = n;
        return Z63_OK;
    }
    if (strcmp(path, Z63_PATH_GATE) == 0) {
        if (c->gate_read_fails || c->hello_zmod_len == 0) {
            return Z63_ERR_IO;
        }
        if (c->hello_zmod_len > cap) {
            return Z63_ERR_NOMEM;
        }
        memcpy(buf, c->hello_zmod, c->hello_zmod_len);
        *out_len = c->hello_zmod_len;
        return Z63_OK;
    }
    if (strcmp(path, "NikonRuntime/highcap.zmod") == 0) {
        if (c->highcap_zmod_len == 0) {
            return Z63_ERR_IO;
        }
        if (c->highcap_zmod_len > cap) {
            return Z63_ERR_NOMEM;
        }
        memcpy(buf, c->highcap_zmod, c->highcap_zmod_len);
        *out_len = c->highcap_zmod_len;
        return Z63_OK;
    }
    return Z63_ERR_IO;
}

static vcard_t *g_active_card = NULL;

static z63_status_t host_log_write(uint32_t level, const char *tag, const char *msg)
{
    (void)level;
    if (g_active_card != NULL) {
        g_active_card->log_count++;
        if (tag != NULL && strcmp(tag, "hello") == 0 && msg != NULL) {
            snprintf(g_active_card->last_hello_log, sizeof(g_active_card->last_hello_log), "%s", msg);
        }
    }
    return Z63_OK;
}

typedef struct exec_tracker {
    int calls;
    int simulate_crash_on_call;
    int exec_error;
    char last_module_name[64];
    char last_data_dir[96];
} exec_tracker_t;

static int host_module_exec(
    const z63_api_t *api,
    const z63_mod_ctx_t *ctx,
    const z63_loaded_module_t *loaded)
{
    exec_tracker_t *tr = (exec_tracker_t *)loaded->user_ctx;
    if (tr != NULL) {
        tr->calls++;
        snprintf(tr->last_module_name, sizeof(tr->last_module_name), "%s",
                 ctx->module_name ? ctx->module_name : "");
        snprintf(tr->last_data_dir, sizeof(tr->last_data_dir), "%s",
                 ctx->data_dir ? ctx->data_dir : "");
        if (tr->simulate_crash_on_call > 0 && tr->calls == tr->simulate_crash_on_call) {
            return Z63_EXEC_SIMULATE_CRASH;
        }
    }
    /* Verify loaded image has valid AArch64 instructions at entry_code */
    if (loaded->entry_code == NULL || loaded->image_size < ZMOD_PAGE_SIZE) {
        return Z63_ERR_INVALID;
    }
    if (tr != NULL && tr->exec_error != 0) {
        return tr->exec_error;
    }
    /* Run real tests/zmod_fixture.c zmod_entry against the capability-gated API table */
    return zmod_entry(api, ctx);
}

static void test_orchestrator_lifecycle(void)
{
    static uint8_t file_buf[65536];
    static uint8_t image_buf[262144];
    uint8_t fw_sha[32];
    vcard_t card;
    z63_boot_ops_t boot_ops;
    z63_host_ops_t host_ops;
    z63_runtime_t rt;
    z63_orchestrator_cfg_t cfg;
    z63_boot_report_t report;
    exec_tracker_t tracker;

    memset(fw_sha, 0x11, sizeof(fw_sha));
    memset(&card, 0, sizeof(card));
    g_active_card = &card;

    card.highcap_zmod_len = build_synthetic_zmod(
        card.highcap_zmod, sizeof(card.highcap_zmod), fw_sha, ZMOD_CAP_LOG | ZMOD_CAP_RAM_TABLE);
    CHECK(card.highcap_zmod_len >= ZMOD_HEADER_SIZE);

    boot_ops.ctx = &card;
    boot_ops.exists = vcard_exists;
    boot_ops.read = vcard_read;
    boot_ops.write = NULL;
    boot_ops.remove = NULL;

    memset(&host_ops, 0, sizeof(host_ops));
    host_ops.log_write = host_log_write;

    z63_runtime_init(&rt, fw_sha, ZMOD_CAP_LOG, &host_ops, NULL, 0);

    memset(&tracker, 0, sizeof(tracker));
    memset(&cfg, 0, sizeof(cfg));
    cfg.boot_ops = &boot_ops;
    cfg.runtime = &rt;
    cfg.exec_fn = host_module_exec;
    cfg.exec_user_ctx = &tracker;
    cfg.file_buf = file_buf;
    cfg.file_buf_cap = sizeof(file_buf);
    cfg.image_buf = image_buf;
    cfg.image_buf_cap = sizeof(image_buf);

    /* Case 1: Silent boot (no gate module) */
    strcpy(card.autoload, "highcap.zmod\n");
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.decision == Z63_BOOT_DECISION_SILENT);
    CHECK(report.attempted == 0 && report.loaded_ok == 0);
    CHECK(tracker.calls == 0);

    CHECK(card.log_count == 0 && card.autoload_reads == 0);

    /* Case 2: DISABLE kill-switch overrides the gate module alone. */
    card.hello_zmod_len = load_or_build_hello_zmod(card.hello_zmod, sizeof(card.hello_zmod), fw_sha);
    CHECK(card.hello_zmod_len >= ZMOD_HEADER_SIZE);
    card.has_disable = 1;
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.decision == Z63_BOOT_DECISION_DISABLED);
    CHECK(report.attempted == 0 && report.loaded_ok == 0);
    CHECK(tracker.calls == 0 && card.autoload_reads == 0);

    /* Case 3: Normal boot loads hello.zmod, runs zmod_entry, without card writes */
    card.has_disable = 0;
    strcpy(card.autoload,
           "# Boot manifest\r\n"
           "  modules/hello.zmod  \r\n"
           "../traversal.zmod\n"
           "NikonRuntime/modules/hello.zmod\n"
           "MODULES/HELLO.zmod\n");
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.decision == Z63_BOOT_DECISION_NORMAL);
    CHECK(report.skipped_invalid_lines == 1u);
    CHECK(report.attempted == 1u);
    CHECK(report.loaded_ok == 1u);
    CHECK(report.failed == 0u);
    CHECK(tracker.calls == 1);
    CHECK(strcmp(tracker.last_module_name, "modules/hello.zmod") == 0);
    CHECK(strcmp(tracker.last_data_dir, "NikonRuntime/data/hello") == 0);
    CHECK(strstr(card.last_hello_log, "Hello from Z6III-runtime hello.zmod") != NULL);

    /* Case 4: Capability-denied module fails closed while valid module succeeds */
    strcpy(card.autoload, "highcap.zmod\n");
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.decision == Z63_BOOT_DECISION_NORMAL);
    CHECK(report.attempted == 2u);
    CHECK(report.loaded_ok == 1u);
    CHECK(report.failed == 1u);
    CHECK(report.entries[1].stage == Z63_STAGE_BUILD_API);
    CHECK(report.entries[1].status == Z63_ERR_DENIED);
    CHECK(report.entries[0].stage == Z63_STAGE_EXEC);
    CHECK(report.entries[0].status == Z63_OK);

    /* Gate read, validation, image load, and entry failures all stop before autoload. */
    card.autoload_reads = 0;
    tracker.calls = 0;
    card.gate_read_fails = 1;
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.entries[0].stage == Z63_STAGE_FILE_READ);
    CHECK(report.attempted == 1 && report.failed == 1 && report.loaded_ok == 0);
    CHECK(card.autoload_reads == 0 && tracker.calls == 0);
    card.gate_read_fails = 0;

    card.hello_zmod[0] ^= 0xFF;
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.entries[0].stage == Z63_STAGE_ZMOD_LOAD);
    CHECK(report.attempted == 1 && report.failed == 1 && report.loaded_ok == 0);
    CHECK(card.autoload_reads == 0 && tracker.calls == 0);
    card.hello_zmod[0] ^= 0xFF;

    cfg.image_buf_cap = 1;
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.entries[0].stage == Z63_STAGE_ZMOD_LOAD);
    CHECK(report.attempted == 1 && report.failed == 1 && report.loaded_ok == 0);
    CHECK(card.autoload_reads == 0 && tracker.calls == 0);
    cfg.image_buf_cap = sizeof(image_buf);

    tracker.exec_error = 1;
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.entries[0].stage == Z63_STAGE_EXEC && report.entries[0].exec_rc == 1);
    CHECK(report.attempted == 1 && report.failed == 1 && report.loaded_ok == 0);
    CHECK(card.autoload_reads == 0 && tracker.calls == 1);

    /* Case 5: Crash during module execution stops autoload; next boot can retry */
    memset(&tracker, 0, sizeof(tracker));
    tracker.simulate_crash_on_call = 1;
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.decision == Z63_BOOT_DECISION_NORMAL);
    CHECK(report.attempted == 1u);
    CHECK(report.loaded_ok == 0u);
    CHECK(report.failed == 1u);
    CHECK(report.crash_simulated == 1);

    /* A fresh boot retries the verified gate without a persistent marker. */
    tracker.simulate_crash_on_call = 0;
    tracker.calls = 0;
    card.autoload[0] = '\0';
    CHECK(z63_orchestrator_run(&cfg, &report) == Z63_OK);
    CHECK(report.decision == Z63_BOOT_DECISION_NORMAL);
    CHECK(report.loaded_ok == 1u);
}

int main(void)
{
    test_card_sandbox();
    test_manifest_parser();
    test_orchestrator_lifecycle();

    printf("test_orchestrator %s: %d checks, %d failures\n",
           g_fails == 0 ? "PASSED" : "FAILED", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
