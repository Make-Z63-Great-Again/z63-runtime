#include "orchestrator.h"
#include "z63_mem.h"

static size_t str_len(const char *s)
{
    size_t n = 0;
    if (s == NULL) {
        return 0;
    }
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

static void append_str(char *dst, size_t cap, size_t *pos, const char *src)
{
    size_t i = 0;
    if (dst == NULL || pos == NULL || src == NULL || cap == 0) {
        return;
    }
    while (src[i] != '\0' && *pos + 1u < cap) {
        dst[*pos] = src[i];
        (*pos)++;
        i++;
    }
    dst[*pos] = '\0';
}

static void append_u32(char *dst, size_t cap, size_t *pos, uint32_t val)
{
    char tmp[12];
    size_t n = 0;
    if (val == 0) {
        tmp[n++] = '0';
    } else {
        while (val > 0 && n < sizeof(tmp)) {
            tmp[n++] = (char)('0' + (val % 10u));
            val /= 10u;
        }
    }
    while (n > 0 && *pos + 1u < cap) {
        dst[*pos] = tmp[--n];
        (*pos)++;
    }
    if (cap > 0) {
        dst[*pos] = '\0';
    }
}

static void orch_log(const z63_runtime_t *rt, uint32_t level, const char *msg)
{
    if (rt != NULL && rt->host.log_write != NULL) {
        (void)rt->host.log_write(level, "orchestrator", msg);
    }
}

static void orch_log_kv(const z63_runtime_t *rt, uint32_t level, const char *prefix, const char *val)
{
    char buf[128];
    size_t pos = 0;
    buf[0] = '\0';
    append_str(buf, sizeof(buf), &pos, prefix);
    append_str(buf, sizeof(buf), &pos, val);
    orch_log(rt, level, buf);
}

static int starts_with_z63rt(const char *path)
{
    static const char root[] = "nikonruntime/";
    for (size_t i = 0; root[i]; ++i) {
        char a = path[i];
        char b = root[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
        if (a != b) return 0;
    }
    return 1;
}

static void build_card_path(char *out, size_t cap, const char *rel_path, const char *root)
{
    size_t pos = 0;
    out[0] = '\0';
    append_str(out, cap, &pos, root);
    append_str(out, cap, &pos, starts_with_z63rt(rel_path) ? rel_path + 13u : rel_path);
}

static void build_data_dir(char *out, size_t cap, const char *rel_path, const char *root)
{
    size_t len = str_len(rel_path);
    size_t base = 0;
    size_t end = len;
    size_t i;
    size_t pos = 0;

    for (i = 0; i < len; i++) {
        if (rel_path[i] == '/') {
            base = i + 1u;
        }
    }
    if (end >= base + 5u &&
        rel_path[end - 5u] == '.' &&
        rel_path[end - 4u] == 'z' &&
        rel_path[end - 3u] == 'm' &&
        rel_path[end - 2u] == 'o' &&
        rel_path[end - 1u] == 'd') {
        end -= 5u;
    }

    out[0] = '\0';
    append_str(out, cap, &pos, root);
    append_str(out, cap, &pos, "data/");
    for (i = base; i < end && pos + 1u < cap; i++) {
        out[pos++] = rel_path[i];
    }
    out[pos] = '\0';
}

static z63_status_t read_card_file(
    const z63_boot_ops_t *boot_ops,
    const z63_runtime_t *rt,
    const char *rel_path,
    uint8_t *buf,
    size_t cap,
    size_t *out_len, const char *root)
{
    char full_path[160];

    if (rel_path == NULL || buf == NULL || cap == 0 || out_len == NULL) {
        return Z63_ERR_INVALID;
    }
    *out_len = 0;

    if (boot_ops != NULL && boot_ops->read != NULL) {
        z63_status_t st;
        build_card_path(full_path, sizeof(full_path), rel_path, root);
        st = boot_ops->read(boot_ops->ctx, full_path, buf, cap, out_len);
        if (st == Z63_OK && *out_len <= cap) {
            return Z63_OK;
        }
        return (st != Z63_OK) ? st : Z63_ERR_NOMEM;
    }

    if (rt != NULL &&
        (rt->available_caps & ZMOD_CAP_CARD_FS) != 0 &&
        rt->host.file_open != NULL &&
        rt->host.file_read != NULL &&
        rt->host.file_close != NULL) {
        const char *sub_path = starts_with_z63rt(rel_path) ? (rel_path + 13u) : rel_path;
        int32_t fd = rt->host.file_open(sub_path, Z63_O_RDONLY);
        int32_t n;
        if (fd < 0) {
            return Z63_ERR_IO;
        }
        n = rt->host.file_read(fd, buf, cap);
        (void)rt->host.file_close(fd);
        if (n < 0) {
            return Z63_ERR_IO;
        }
        if ((size_t)n > cap) {
            return Z63_ERR_NOMEM;
        }
        *out_len = (size_t)n;
        return Z63_OK;
    }

    return Z63_ERR_UNSUPPORTED;
}

z63_boot_decision_t z63_boot_guard_enter(z63_boot_guard_t *guard, const z63_boot_ops_t *boot_ops)
{
    z63_boot_result_t res = z63_boot_guard_begin(guard, boot_ops);
    if (res == Z63_BOOT_DISABLED) {
        return Z63_BOOT_DECISION_DISABLED;
    }
    if (res == Z63_BOOT_SILENT) {
        return Z63_BOOT_DECISION_SILENT;
    }

    if (res == Z63_BOOT_ACTIVE) {
        return Z63_BOOT_DECISION_NORMAL;
    }
    return Z63_BOOT_DECISION_ERROR;
}

/* FAT/exFAT paths are case-insensitive. */
static int is_gate_path(const char *path)
{
    static const char gate[] = Z63_REL_PATH_GATE;
    size_t i;
    for (i = 0; i < sizeof(gate); i++) {
        char c = path[i];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c + ('a' - 'A'));
        }
        if (c != gate[i]) {
            return 0;
        }
    }
    return 1;
}

static void run_module(const z63_orchestrator_cfg_t *cfg, z63_boot_report_t *out_report,
                       const char *rel_path, const char *root)
{
    z63_entry_result_t *er = &out_report->entries[out_report->attempted];
    z63_status_t st;
    size_t mod_len = 0;
    z63_zmod_info_t info;
    z63_zmod_err_t zerr;
    z63_module_instance_t temporary;
    z63_module_instance_t *instance = &temporary;
    z63_loaded_module_t loaded;
    int exec_rc;
    uint8_t *image = cfg->image_buf;
    size_t image_cap = cfg->image_buf_cap;

    out_report->attempted++;
    memcpy(er->rel_path, rel_path, str_len(rel_path) + 1u);

    /* Double-check relative path with sandbox validator */
    er->stage = Z63_STAGE_PATH_CHECK;
    if (z63_sandbox_validate_rel_path(rel_path) != Z63_OK) {
        er->status = Z63_ERR_INVALID;
        out_report->failed++;
        orch_log_kv(cfg->runtime, 3u, "sandbox rejected path: ", rel_path);
        return;
    }

    if (cfg->image_slots) {
        if (out_report->loaded_ok >= cfg->image_slots) {
            er->status = Z63_ERR_NOMEM;
            out_report->failed++;
            orch_log_kv(cfg->runtime, 3u, "no resident module slot: ", rel_path);
            return;
        }
        if (cfg->image_pool_size) {
            size_t remaining = cfg->image_pool_size - out_report->resident_bytes;
            image += out_report->resident_bytes;
            if (image_cap > remaining) image_cap = remaining;
        } else {
            image += out_report->loaded_ok * cfg->image_buf_cap;
        }
        if (cfg->instances)
            instance = &cfg->instances[out_report->loaded_ok];
    }

    /* Read .zmod binary into scratch file_buf */
    er->stage = Z63_STAGE_FILE_READ;
    st = read_card_file(cfg->boot_ops, cfg->runtime, rel_path,
                        cfg->file_buf, cfg->file_buf_cap, &mod_len, root);
    if (st != Z63_OK) {
        er->status = st;
        out_report->failed++;
        orch_log_kv(cfg->runtime, 3u, "failed to read module: ", rel_path);
        return;
    }

    /* Validate, zero-fill, copy segments, and relocate into image_buf */
    er->stage = Z63_STAGE_ZMOD_LOAD;
    memset(&info, 0, sizeof(info));
    zerr = z63_zmod_load(cfg->file_buf, mod_len, cfg->runtime->fw_sha256,
                         image, image_cap, &info);
    er->loader_err = zerr;
    if (zerr != Z63_ZMOD_OK) {
        er->status = Z63_ERR_INVALID;
        out_report->failed++;
        orch_log_kv(cfg->runtime, 3u, "zmod validation/load failed: ", rel_path);
        return;
    }

    /* Build capability-gated ABI service table */
    er->stage = Z63_STAGE_BUILD_API;
    st = z63_runtime_build_api(cfg->runtime, info.required_caps, &instance->api);
    if (st != Z63_OK) {
        er->status = st;
        out_report->failed++;
        orch_log_kv(cfg->runtime, 3u, "capability gate denied module: ", rel_path);
        return;
    }

    if (cfg->runtime->host.cache_sync_exec != NULL) {
        cfg->runtime->host.cache_sync_exec(image, info.loaded_image_size);
    }

    /* Prepare module context & loaded module descriptor */
    build_data_dir(instance->data_dir, sizeof(instance->data_dir), rel_path, root);
    memcpy(instance->path, rel_path, str_len(rel_path) + 1u);
    instance->context = (z63_mod_ctx_t){
        .struct_size = sizeof(instance->context),
        .instance_id = (uint32_t)out_report->attempted,
        .kind = (uint32_t)info.kind,
        .module_name = instance->path,
        .data_dir = instance->data_dir
    };

    memset(&loaded, 0, sizeof(loaded));
    loaded.rel_path = instance->path;
    loaded.image_base = image;
    loaded.image_size = info.loaded_image_size;
    loaded.entry_offset = info.entry_offset;
    loaded.entry_code = image + info.entry_offset;
    loaded.info = info;
    loaded.user_ctx = cfg->exec_user_ctx;

    /* Execute module entry callback */
    er->stage = Z63_STAGE_EXEC;
    exec_rc = cfg->exec_fn(&instance->api, &instance->context, &loaded);
    er->exec_rc = exec_rc;
    /* Scratch images and unsuccessful initializers cannot retain BLE leases. */
    if (exec_rc != Z63_OK || instance == &temporary) {
        z63_status_t cleanup = z63_runtime_unload_api(&instance->api);
        if (cleanup != Z63_OK) {
            out_report->cleanup_error = cleanup;
            exec_rc = cleanup;
        }
    }

    if (exec_rc == Z63_EXEC_SIMULATE_CRASH) {
        er->status = Z63_ERR_IO;
        out_report->failed++;
        out_report->crash_simulated = 1;
        orch_log_kv(cfg->runtime, 3u, "simulated crash in module: ", rel_path);
        return;
    }

    if (exec_rc != Z63_OK) {
        er->status = (z63_status_t)exec_rc;
        out_report->failed++;
        orch_log_kv(cfg->runtime, 3u, "module entry returned error: ", rel_path);
        return;
    }

    er->status = Z63_OK;
    out_report->loaded_ok++;
    if (cfg->image_pool_size)
        out_report->resident_bytes += info.loaded_image_size;
    orch_log_kv(cfg->runtime, 1u, "module loaded ok: ", rel_path);
}

static int valid_cfg(const z63_orchestrator_cfg_t *cfg)
{
    return cfg && cfg->runtime && cfg->exec_fn && cfg->file_buf &&
           cfg->file_buf_cap && cfg->image_buf && cfg->image_buf_cap &&
           cfg->image_slots <= SIZE_MAX / cfg->image_buf_cap &&
           (!cfg->image_pool_size || (cfg->image_slots && cfg->instances &&
            cfg->image_pool_size % ZMOD_PAGE_SIZE == 0 &&
            (uintptr_t)cfg->image_buf % ZMOD_PAGE_SIZE == 0));
}

z63_status_t z63_orchestrator_run_modules(const z63_orchestrator_cfg_t *cfg,
                                       z63_boot_report_t *out_report, const char *root)
{
    z63_manifest_t manifest;
    size_t autoload_len = 0;
    z63_status_t st;

    if (!valid_cfg(cfg) || !out_report || !root)
        return Z63_ERR_INVALID;
    memset(out_report, 0, sizeof(*out_report));
    out_report->decision = Z63_BOOT_DECISION_NORMAL;
    orch_log(cfg->runtime, 1u, "boot_guard: normal (activation gate present)");

    {
        char gate_path[128];
        build_card_path(gate_path, sizeof(gate_path), Z63_REL_PATH_GATE, root);
        int has_gate = (cfg->boot_ops && cfg->boot_ops->exists)
                           ? cfg->boot_ops->exists(cfg->boot_ops->ctx, gate_path)
                           : 1;
        if (has_gate == 1) {
            run_module(cfg, out_report, Z63_REL_PATH_GATE, root);
            if (out_report->cleanup_error) return out_report->cleanup_error;
            if (out_report->crash_simulated) {
                return Z63_OK;
            }
            if (out_report->loaded_ok == 0) {
                goto finish;
            }
        }
    }

    st = read_card_file(cfg->boot_ops, cfg->runtime, Z63_REL_PATH_AUTOLOAD,
                        cfg->file_buf, cfg->file_buf_cap, &autoload_len, root);
    if (st != Z63_OK) {
        orch_log(cfg->runtime, 2u, "autoload.txt not found or unreadable; skipping autoload");
        goto finish;
    }

    st = z63_manifest_parse((const char *)cfg->file_buf, autoload_len, &manifest);
    if (st != Z63_OK) {
        orch_log(cfg->runtime, 3u, "autoload.txt manifest parse failed");
        return st;
    }

    out_report->skipped_invalid_lines = manifest.skipped_invalid_lines;

    for (size_t i = 0; i < manifest.count; i++) {
        const char *rel_path = manifest.entries[i];
        const char *card_path = starts_with_z63rt(rel_path) ? rel_path + 13u : rel_path;
        if (is_gate_path(card_path)) {
            continue;
        }
        run_module(cfg, out_report, rel_path, root);
        if (out_report->cleanup_error) return out_report->cleanup_error;
        if (out_report->crash_simulated) {
            return Z63_OK;
        }
    }

finish:
    /* Log structured boot summary. */
    {
        char summary[128];
        size_t pos = 0;
        summary[0] = '\0';
        append_str(summary, sizeof(summary), &pos, "boot summary: attempted=");
        append_u32(summary, sizeof(summary), &pos, (uint32_t)out_report->attempted);
        append_str(summary, sizeof(summary), &pos, " ok=");
        append_u32(summary, sizeof(summary), &pos, (uint32_t)out_report->loaded_ok);
        append_str(summary, sizeof(summary), &pos, " failed=");
        append_u32(summary, sizeof(summary), &pos, (uint32_t)out_report->failed);
        append_str(summary, sizeof(summary), &pos, " skipped=");
        append_u32(summary, sizeof(summary), &pos, (uint32_t)out_report->skipped_invalid_lines);
        orch_log(cfg->runtime, 1u, summary);
    }

    return Z63_OK;
}

z63_status_t z63_orchestrator_run(const z63_orchestrator_cfg_t *cfg, z63_boot_report_t *out_report)
{
    z63_boot_guard_t guard;
    z63_boot_decision_t decision;
    z63_status_t st;

    if (cfg == NULL || out_report == NULL) {
        return Z63_ERR_INVALID;
    }

    memset(out_report, 0, sizeof(*out_report));

    if (!valid_cfg(cfg)) {
        out_report->decision = Z63_BOOT_DECISION_ERROR;
        return Z63_ERR_INVALID;
    }

    decision = z63_boot_guard_enter(&guard, cfg->boot_ops);
    out_report->decision = decision;

    if (decision == Z63_BOOT_DECISION_SILENT) {
        return Z63_OK;
    }
    if (decision == Z63_BOOT_DECISION_DISABLED) {
        orch_log(cfg->runtime, 2u, "boot_guard: disabled (DISABLE kill-switch)");
        return Z63_OK;
    }

    if (decision != Z63_BOOT_DECISION_NORMAL) {
        orch_log(cfg->runtime, 3u, "boot_guard: error");
        return Z63_ERR_IO;
    }

    st = z63_orchestrator_run_modules(cfg, out_report, "NikonRuntime/");
    if (cfg->simulate_crash) out_report->crash_simulated = 1;
    return st;
}
