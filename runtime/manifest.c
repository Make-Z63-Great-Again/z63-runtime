#include "manifest.h"
#include "card_sandbox.h"
#include "z63_mem.h"

static int is_trim_ws(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static int str_eq(const char *a, const char *b)
{
    size_t i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return a[i] == b[i];
}

static int has_valid_zmod_suffix(const char *path, size_t len)
{
    size_t base_start = 0;
    size_t i;

    if (len < 6u) {
        return 0;
    }
    if (path[len - 5u] != '.' ||
        path[len - 4u] != 'z' ||
        path[len - 3u] != 'm' ||
        path[len - 2u] != 'o' ||
        path[len - 1u] != 'd') {
        return 0;
    }

    for (i = 0; i < len; i++) {
        if (path[i] == ' ' || path[i] == '\t') {
            return 0;
        }
        if (path[i] == '/') {
            base_start = i + 1u;
        }
    }

    /* Basename before ".zmod" must be non-empty and must not start with '.' */
    if (base_start + 5u >= len || path[base_start] == '.') {
        return 0;
    }

    return 1;
}

z63_status_t z63_manifest_parse(const char *text, size_t len, z63_manifest_t *out_manifest)
{
    size_t pos = 0;

    if (out_manifest == NULL || (text == NULL && len != 0)) {
        return Z63_ERR_INVALID;
    }

    memset(out_manifest, 0, sizeof(*out_manifest));

    while (pos < len) {
        size_t start = pos;
        size_t end;
        size_t n;
        size_t i;
        int has_nul = 0;
        int is_dup = 0;
        char candidate[Z63_MANIFEST_NAME_MAX];

        while (pos < len && text[pos] != '\n') {
            pos++;
        }
        end = pos;
        if (pos < len) {
            pos++; /* consume '\n' */
        }

        while (start < end && is_trim_ws(text[start])) {
            start++;
        }
        while (end > start && is_trim_ws(text[end - 1u])) {
            end--;
        }

        n = end - start;
        if (n == 0 || text[start] == '#') {
            continue;
        }

        for (i = start; i < end; i++) {
            if (text[i] == '\0') {
                has_nul = 1;
                break;
            }
        }
        if (has_nul || n >= Z63_MANIFEST_NAME_MAX) {
            out_manifest->skipped_invalid_lines++;
            continue;
        }

        memcpy(candidate, text + start, n);
        candidate[n] = '\0';

        if (z63_sandbox_validate_rel_path(candidate) != Z63_OK ||
            !has_valid_zmod_suffix(candidate, n)) {
            out_manifest->skipped_invalid_lines++;
            continue;
        }

        for (i = 0; i < out_manifest->count; i++) {
            if (str_eq(out_manifest->entries[i], candidate)) {
                is_dup = 1;
                break;
            }
        }
        if (is_dup) {
            out_manifest->duplicate_count++;
            continue;
        }

        if (out_manifest->count >= Z63_MANIFEST_MAX_ENTRIES) {
            out_manifest->skipped_invalid_lines++;
            continue;
        }

        memcpy(out_manifest->entries[out_manifest->count], candidate, n + 1u);
        out_manifest->count++;
    }

    return Z63_OK;
}
