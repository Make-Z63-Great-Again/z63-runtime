#include "card_sandbox.h"

static char ascii_upper(char c)
{
    if (c >= 'a' && c <= 'z') {
        return (char)(c - ('a' - 'A'));
    }
    return c;
}

z63_status_t z63_sandbox_validate_rel_path(const char *rel_path)
{
    size_t i = 0;
    size_t seg_start = 0;

    if (rel_path == NULL || rel_path[0] == '\0') {
        return Z63_ERR_INVALID;
    }
    if (rel_path[0] == '/') {
        return Z63_ERR_INVALID;
    }

    while (i < Z63_SANDBOX_PATH_MAX && rel_path[i] != '\0') {
        uint8_t ch = (uint8_t)rel_path[i];
        if (ch < 0x20u || ch >= 0x7Fu) {
            return Z63_ERR_INVALID;
        }
        if (ch == (uint8_t)'\\') {
            return Z63_ERR_INVALID;
        }
        if (ch == (uint8_t)'/') {
            size_t seg_len = i - seg_start;
            if (seg_len == 0) {
                /* Consecutive '//' */
                return Z63_ERR_INVALID;
            }
            if (seg_len == 1u && rel_path[seg_start] == '.') {
                return Z63_ERR_INVALID;
            }
            if (seg_len == 2u && rel_path[seg_start] == '.' && rel_path[seg_start + 1u] == '.') {
                return Z63_ERR_INVALID;
            }
            seg_start = i + 1u;
        }
        i++;
    }

    /* Reject length >= Z63_SANDBOX_PATH_MAX (128) */
    if (i >= Z63_SANDBOX_PATH_MAX) {
        return Z63_ERR_INVALID;
    }

    /* Validate final segment (also rejects trailing '/') */
    {
        size_t seg_len = i - seg_start;
        if (seg_len == 0) {
            return Z63_ERR_INVALID;
        }
        if (seg_len == 1u && rel_path[seg_start] == '.') {
            return Z63_ERR_INVALID;
        }
        if (seg_len == 2u && rel_path[seg_start] == '.' && rel_path[seg_start + 1u] == '.') {
            return Z63_ERR_INVALID;
        }
    }

    return Z63_OK;
}

z63_status_t z63_sandbox_validate_dcim_media_path(const char *rel_path)
{
    size_t i;
    size_t len = 0;
    size_t second_slash = 0;
    size_t file_start;
    size_t file_len;
    char e1, e2, e3;

    if (z63_sandbox_validate_rel_path(rel_path) != Z63_OK) {
        return Z63_ERR_INVALID;
    }

    while (rel_path[len] != '\0') {
        len++;
    }

    /* Must start with "DCIM/" */
    if (len < 11u ||
        rel_path[0] != 'D' ||
        rel_path[1] != 'C' ||
        rel_path[2] != 'I' ||
        rel_path[3] != 'M' ||
        rel_path[4] != '/') {
        return Z63_ERR_INVALID;
    }

    /* Find the single slash separating <subdir> and <file> */
    for (i = 5u; i < len; i++) {
        if (rel_path[i] == '/') {
            if (second_slash != 0) {
                /* More than 3 path segments (DCIM/<subdir>/<a>/<b>) is rejected */
                return Z63_ERR_INVALID;
            }
            second_slash = i;
        }
    }

    /* Must have non-empty <subdir> that does not start with '.' */
    if (second_slash <= 5u || rel_path[5] == '.') {
        return Z63_ERR_INVALID;
    }

    file_start = second_slash + 1u;
    file_len = len - file_start;
    /* Must have at least 1 filename character before ".EXT" (so >= 5 chars) and not start with '.' */
    if (file_len < 5u || rel_path[file_start] == '.') {
        return Z63_ERR_INVALID;
    }

    if (rel_path[len - 4u] != '.') {
        return Z63_ERR_INVALID;
    }

    e1 = ascii_upper(rel_path[len - 3u]);
    e2 = ascii_upper(rel_path[len - 2u]);
    e3 = ascii_upper(rel_path[len - 1u]);

    /* Allowed media extensions: MP4, MOV, NEV */
    if ((e1 == 'M' && e2 == 'P' && e3 == '4') ||
        (e1 == 'M' && e2 == 'O' && e3 == 'V') ||
        (e1 == 'N' && e2 == 'E' && e3 == 'V')) {
        return Z63_OK;
    }

    return Z63_ERR_INVALID;
}
