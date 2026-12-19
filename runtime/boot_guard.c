#include "boot_guard.h"
#include "z63_mem.h"

z63_boot_result_t z63_boot_guard_begin(z63_boot_guard_t *g, const z63_fs_ops_t *fs)
{
    int r;

    if (g == NULL) {
        return Z63_BOOT_ERROR_SILENT;
    }
    g->fs = fs;
    g->state = Z63_BOOT_SILENT;
    if (fs == NULL || fs->exists == NULL) {
        return g->state;
    }
    r = fs->exists(fs->ctx, Z63_PATH_DISABLE);
    if (r != 0) {
        g->state = r > 0 ? Z63_BOOT_DISABLED : Z63_BOOT_ERROR_SILENT;
        return g->state;
    }
    r = fs->exists(fs->ctx, Z63_PATH_GATE);
    if (r < 0) {
        g->state = Z63_BOOT_ERROR_SILENT;
        return g->state;
    }
    if (r == 0) {
        return g->state;
    }
    g->state = Z63_BOOT_ACTIVE;
    return g->state;
}

static int id_char_ok(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '_' || c == '-' || c == '.';
}

static int is_ws(char c) { return c == ' ' || c == '\t' || c == '\r'; }

static int id_valid(const char *s, size_t n)
{
    size_t i;
    if (n == 0 || n > Z63_MODULE_ID_MAX || s[0] == '.') {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (!id_char_ok(s[i])) {
            return 0; /* also rejects '/', '\\', NUL, spaces */
        }
        if (s[i] == '.' && i + 1 < n && s[i + 1] == '.') {
            return 0;
        }
    }
    return 1;
}

z63_status_t z63_whitelist_parse(const char *text, size_t len,
                                 z63_module_id_t *out, size_t max,
                                 size_t *out_count, size_t *out_rejected)
{
    size_t pos = 0, count = 0, rejected = 0;

    if ((text == NULL && len != 0) || (out == NULL && max != 0) || out_count == NULL) {
        return Z63_ERR_INVALID;
    }
    while (pos < len) {
        size_t start = pos, end, n;
        while (pos < len && text[pos] != '\n') {
            pos++;
        }
        end = pos;
        if (pos < len) {
            pos++; /* skip newline */
        }
        while (start < end && is_ws(text[start])) start++;
        while (end > start && is_ws(text[end - 1])) end--;
        n = end - start;
        if (n == 0 || text[start] == '#') {
            continue;
        }
        if (!id_valid(text + start, n)) {
            rejected++;
            continue;
        }
        if (count >= max) {
            rejected++;
            continue;
        }
        memcpy(out[count].id, text + start, n);
        out[count].id[n] = '\0';
        count++;
    }
    *out_count = count;
    if (out_rejected != NULL) {
        *out_rejected = rejected;
    }
    return Z63_OK;
}

z63_status_t z63_boot_guard_load_whitelist(const z63_boot_guard_t *g,
                                           char *scratch, size_t scratch_cap,
                                           z63_module_id_t *out, size_t max,
                                           size_t *out_count, size_t *out_rejected)
{
    size_t n = 0;
    z63_status_t st;

    if (g == NULL || g->fs == NULL || g->fs->read == NULL || scratch == NULL || out_count == NULL) {
        return Z63_ERR_INVALID;
    }
    *out_count = 0;
    if (g->state != Z63_BOOT_ACTIVE) {
        return Z63_ERR_DENIED;
    }
    st = g->fs->read(g->fs->ctx, Z63_PATH_WHITELIST, scratch, scratch_cap, &n);
    if (st != Z63_OK) {
        return st;
    }
    if (n > scratch_cap) {
        return Z63_ERR_INVALID;
    }
    return z63_whitelist_parse(scratch, n, out, max, out_count, out_rejected);
}
