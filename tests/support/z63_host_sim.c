#include "z63_host_sim.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static z63_host_sim_t *g_active_sim = NULL;

static int mkdir_if_missing(const char *path)
{
    if (mkdir(path, 0755) == 0 || errno == EEXIST) {
        return 0;
    }
    return -1;
}

static int ensure_parent_dirs(const char *full_path)
{
    char tmp[1024];
    size_t len, i;

    len = strlen(full_path);
    if (len == 0u || len >= sizeof(tmp)) {
        return -1;
    }
    memcpy(tmp, full_path, len + 1u);

    for (i = 1u; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (mkdir_if_missing(tmp) != 0) {
                return -1;
            }
            tmp[i] = '/';
        }
    }
    return 0;
}

/* Validate a relative sub-path:
 * - No leading '/', no '\\', no control chars (< 0x20)
 * - No empty path components ("//")
 * - No "." or ".." components
 * allow_empty == 1 permits "" (for root directory listing of Z63RT). */
static int validate_rel_subpath(const char *sub, int allow_empty)
{
    size_t i = 0u, seg_start = 0u, len;

    if (sub == NULL) {
        return 0;
    }
    len = strlen(sub);
    if (len == 0u) {
        return allow_empty ? 1 : 0;
    }
    if (len > 240u || sub[0] == '/') {
        return 0;
    }
    for (i = 0u; i <= len; i++) {
        char c = sub[i];
        if (c != '\0' && ((unsigned char)c < 0x20u || c == '\\')) {
            return 0;
        }
        if (c == '/' || c == '\0') {
            size_t seg_len = i - seg_start;
            if (seg_len == 0u) {
                /* Allow a single trailing slash for directories if allow_empty */
                if (c == '\0' && allow_empty && i > 0u) {
                    break;
                }
                return 0;
            }
            if ((seg_len == 1u && sub[seg_start] == '.') ||
                (seg_len == 2u && sub[seg_start] == '.' && sub[seg_start + 1u] == '.')) {
                return 0;
            }
            seg_start = i + 1u;
        }
    }
    return 1;
}

/* Resolve a sandboxed Z63RT path into full_out.
 * Accepts "NikonRuntime/<subpath>" or "<subpath>" (as long as <subpath> does not target "DCIM").
 * Rejects "..", leading "/", "\\", etc. */
static z63_status_t resolve_z63rt_path(
    const z63_host_sim_t *sim,
    const char *rel_path,
    int is_dir,
    char *full_out,
    size_t full_cap
)
{
    const char *sub;
    int n;

    if (sim == NULL || rel_path == NULL || full_out == NULL) {
        return Z63_ERR_INVALID;
    }
    if (rel_path[0] == '/' || strchr(rel_path, '\\') != NULL) {
        return Z63_ERR_DENIED;
    }

    if (strcmp(rel_path, "Z63RT") == 0 || strcmp(rel_path, "NikonRuntime/") == 0) {
        if (!is_dir) {
            return Z63_ERR_DENIED;
        }
        sub = "";
    } else if (strncmp(rel_path, "NikonRuntime/", 6u) == 0) {
        sub = rel_path + 6u;
    } else if (strcmp(rel_path, "DCIM") == 0 || strncmp(rel_path, "DCIM/", 5u) == 0) {
        return Z63_ERR_DENIED;
    } else {
        sub = rel_path;
    }

    if (!validate_rel_subpath(sub, is_dir)) {
        return Z63_ERR_DENIED;
    }

    if (sub[0] == '\0') {
        n = snprintf(full_out, full_cap, "%s/Z63RT", sim->card_root);
    } else {
        n = snprintf(full_out, full_cap, "%s/NikonRuntime/%s", sim->card_root, sub);
    }
    if (n < 0 || (size_t)n >= full_cap) {
        return Z63_ERR_INVALID;
    }
    return Z63_OK;
}

static int has_allowed_media_ext(const char *path)
{
    size_t len = strlen(path);
    const char *ext;
    char e0, e1, e2, e3;

    if (len < 5u) {
        return 0;
    }
    ext = path + (len - 4u);
    e0 = ext[0];
    e1 = (char)toupper((unsigned char)ext[1]);
    e2 = (char)toupper((unsigned char)ext[2]);
    e3 = (char)toupper((unsigned char)ext[3]);
    if (e0 != '.') {
        return 0;
    }
    if (e1 == 'M' && e2 == 'O' && e3 == 'V') {
        return 1;
    }
    if (e1 == 'M' && e2 == 'P' && e3 == '4') {
        return 1;
    }
    if (e1 == 'N' && e2 == 'E' && e3 == 'V') {
        return 1;
    }
    return 0;
}

/* Resolve a sandboxed DCIM media path.
 * Must start with "DCIM/", pass strict traversal checks, and end in .MOV / .MP4 / .NEV. */
static z63_status_t resolve_dcim_media_path(
    const z63_host_sim_t *sim,
    const char *dcim_rel_path,
    char *full_out,
    size_t full_cap
)
{
    const char *sub;
    int n;

    if (sim == NULL || dcim_rel_path == NULL || full_out == NULL) {
        return Z63_ERR_INVALID;
    }
    if (strncmp(dcim_rel_path, "DCIM/", 5u) != 0) {
        return Z63_ERR_DENIED;
    }
    sub = dcim_rel_path + 5u;
    if (!validate_rel_subpath(sub, 0)) {
        return Z63_ERR_DENIED;
    }
    if (!has_allowed_media_ext(sub)) {
        return Z63_ERR_DENIED;
    }
    n = snprintf(full_out, full_cap, "%s/DCIM/%s", sim->card_root, sub);
    if (n < 0 || (size_t)n >= full_cap) {
        return Z63_ERR_INVALID;
    }
    return Z63_OK;
}

/* ---------------- z63_host_ops_t ABI callbacks ---------------- */

static z63_status_t sim_op_log_write(uint32_t level, const char *tag, const char *msg)
{
    char log_path[1024];
    FILE *fp;

    if (g_active_sim == NULL || tag == NULL || msg == NULL) {
        return Z63_ERR_INVALID;
    }
    snprintf(log_path, sizeof(log_path), "%s/NikonRuntime/runtime.log", g_active_sim->card_root);
    ensure_parent_dirs(log_path);
    fp = fopen(log_path, "ab");
    if (fp == NULL) {
        return Z63_ERR_IO;
    }
    fprintf(fp, "[%llu][L%u][%s] %s\n",
            (unsigned long long)g_active_sim->sim_uptime_ms,
            (unsigned)level,
            tag,
            msg);
    fclose(fp);
    g_active_sim->log_count++;
    return Z63_OK;
}

static void *sim_op_alloc_rw(size_t size, size_t align)
{
    void *ptr = NULL;
    size_t eff_align = (align < sizeof(void *)) ? sizeof(void *) : align;

    if (g_active_sim == NULL || size == 0u) {
        return NULL;
    }
    if ((eff_align & (eff_align - 1u)) != 0u) {
        return NULL;
    }
    if (posix_memalign(&ptr, eff_align, size) != 0) {
        return NULL;
    }
    memset(ptr, 0, size);
    return ptr;
}

static void sim_op_free_rw(void *ptr)
{
    free(ptr);
}

static void sim_op_cache_sync_exec(void *addr, size_t size)
{
    (void)addr;
    (void)size;
}

static int32_t sim_op_file_open(const char *rel_path, uint32_t mode)
{
    char full_path[1024];
    z63_status_t st;
    const char *fmode;
    FILE *fp;
    size_t slot;
    uint32_t rw;

    if (g_active_sim == NULL || rel_path == NULL) {
        return Z63_ERR_INVALID;
    }
    st = resolve_z63rt_path(g_active_sim, rel_path, 0, full_path, sizeof(full_path));
    if (st != Z63_OK) {
        return (int32_t)st;
    }

    rw = mode & 0x03u;
    if (rw == Z63_O_RDONLY) {
        if ((mode & (Z63_O_CREAT | Z63_O_TRUNC | Z63_O_APPEND)) != 0u) {
            return Z63_ERR_INVALID;
        }
        fmode = "rb";
    } else if (rw == Z63_O_WRONLY || rw == Z63_O_RDWR) {
        if ((mode & Z63_O_CREAT) != 0u) {
            if (ensure_parent_dirs(full_path) != 0) {
                return Z63_ERR_IO;
            }
        }
        if ((mode & Z63_O_APPEND) != 0u) {
            fmode = (rw == Z63_O_RDWR) ? "a+b" : "ab";
        } else if ((mode & Z63_O_TRUNC) != 0u) {
            fmode = (rw == Z63_O_RDWR) ? "w+b" : "wb";
        } else if ((mode & Z63_O_CREAT) != 0u) {
            fp = fopen(full_path, "r+b");
            if (fp == NULL) {
                fp = fopen(full_path, "w+b");
            }
            fmode = NULL;
        } else {
            fmode = "r+b";
        }
    } else {
        return Z63_ERR_INVALID;
    }

    if (fmode != NULL) {
        fp = fopen(full_path, fmode);
    }
    if (fp == NULL) {
        return Z63_ERR_IO;
    }

    for (slot = 1u; slot < Z63_SIM_MAX_FDS; slot++) {
        if (!g_active_sim->files[slot].used) {
            g_active_sim->files[slot].used = 1;
            g_active_sim->files[slot].fp = fp;
            g_active_sim->files[slot].mode = mode;
            return (int32_t)slot;
        }
    }
    fclose(fp);
    return Z63_ERR_BUSY;
}

static int32_t sim_op_file_read(int32_t fd, void *buf, size_t len)
{
    FILE *fp;
    size_t n;

    if (g_active_sim == NULL || buf == NULL || fd <= 0 || (size_t)fd >= Z63_SIM_MAX_FDS) {
        return Z63_ERR_INVALID;
    }
    if (!g_active_sim->files[fd].used) {
        return Z63_ERR_INVALID;
    }
    if ((g_active_sim->files[fd].mode & 0x03u) == Z63_O_WRONLY) {
        return Z63_ERR_DENIED;
    }
    fp = (FILE *)g_active_sim->files[fd].fp;
    n = fread(buf, 1u, len, fp);
    if (n == 0u && ferror(fp)) {
        return Z63_ERR_IO;
    }
    return (int32_t)n;
}

static int32_t sim_op_file_write(int32_t fd, const void *buf, size_t len)
{
    FILE *fp;
    size_t n;

    if (g_active_sim == NULL || buf == NULL || fd <= 0 || (size_t)fd >= Z63_SIM_MAX_FDS) {
        return Z63_ERR_INVALID;
    }
    if (!g_active_sim->files[fd].used) {
        return Z63_ERR_INVALID;
    }
    if ((g_active_sim->files[fd].mode & 0x03u) == Z63_O_RDONLY) {
        return Z63_ERR_DENIED;
    }
    fp = (FILE *)g_active_sim->files[fd].fp;
    n = fwrite(buf, 1u, len, fp);
    if (n != len) {
        return Z63_ERR_IO;
    }
    fflush(fp);
    return (int32_t)n;
}

static z63_status_t sim_op_file_close(int32_t fd)
{
    if (g_active_sim == NULL || fd <= 0 || (size_t)fd >= Z63_SIM_MAX_FDS) {
        return Z63_ERR_INVALID;
    }
    if (!g_active_sim->files[fd].used) {
        return Z63_ERR_INVALID;
    }
    fclose((FILE *)g_active_sim->files[fd].fp);
    g_active_sim->files[fd].used = 0;
    g_active_sim->files[fd].fp = NULL;
    g_active_sim->files[fd].mode = 0u;
    return Z63_OK;
}

static int64_t sim_op_file_seek(int32_t fd, int64_t offset, uint32_t whence)
{
    FILE *fp;
    int sys_whence;
    long pos;

    if (g_active_sim == NULL || fd <= 0 || (size_t)fd >= Z63_SIM_MAX_FDS) {
        return Z63_ERR_INVALID;
    }
    if (!g_active_sim->files[fd].used) {
        return Z63_ERR_INVALID;
    }
    if (whence == Z63_SEEK_SET) {
        sys_whence = SEEK_SET;
    } else if (whence == Z63_SEEK_CUR) {
        sys_whence = SEEK_CUR;
    } else if (whence == Z63_SEEK_END) {
        sys_whence = SEEK_END;
    } else {
        return Z63_ERR_INVALID;
    }
    fp = (FILE *)g_active_sim->files[fd].fp;
    if (fseek(fp, (long)offset, sys_whence) != 0) {
        return Z63_ERR_IO;
    }
    pos = ftell(fp);
    if (pos < 0) {
        return Z63_ERR_IO;
    }
    return (int64_t)pos;
}

static int32_t sim_op_dir_open(const char *rel_path)
{
    char full_path[1024];
    z63_status_t st;
    DIR *dirp;
    size_t slot;

    if (g_active_sim == NULL || rel_path == NULL) {
        return Z63_ERR_INVALID;
    }
    st = resolve_z63rt_path(g_active_sim, rel_path, 1, full_path, sizeof(full_path));
    if (st != Z63_OK) {
        return (int32_t)st;
    }
    dirp = opendir(full_path);
    if (dirp == NULL) {
        return Z63_ERR_IO;
    }
    for (slot = 1u; slot < Z63_SIM_MAX_DIRS; slot++) {
        if (!g_active_sim->dirs[slot].used) {
            g_active_sim->dirs[slot].used = 1;
            g_active_sim->dirs[slot].dirp = dirp;
            snprintf(
                g_active_sim->dirs[slot].dir_full_path,
                sizeof(g_active_sim->dirs[slot].dir_full_path),
                "%s",
                full_path
            );
            return (int32_t)slot;
        }
    }
    closedir(dirp);
    return Z63_ERR_BUSY;
}

static z63_status_t sim_op_dir_read(int32_t dir_fd, z63_dir_entry_t *out_entry)
{
    DIR *dirp;
    struct dirent *de;

    if (g_active_sim == NULL || out_entry == NULL || dir_fd <= 0 || (size_t)dir_fd >= Z63_SIM_MAX_DIRS) {
        return Z63_ERR_INVALID;
    }
    if (!g_active_sim->dirs[dir_fd].used) {
        return Z63_ERR_INVALID;
    }
    dirp = (DIR *)g_active_sim->dirs[dir_fd].dirp;
    while ((de = readdir(dirp)) != NULL) {
        char child_path[1280];
        struct stat st;

        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
            continue;
        }
        memset(out_entry, 0, sizeof(*out_entry));
        snprintf(out_entry->name, sizeof(out_entry->name), "%s", de->d_name);
        snprintf(
            child_path,
            sizeof(child_path),
            "%s/%s",
            g_active_sim->dirs[dir_fd].dir_full_path,
            de->d_name
        );
        if (stat(child_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                out_entry->type = Z63_DIR_ENTRY_DIR;
                out_entry->size_bytes = 0u;
            } else {
                out_entry->type = Z63_DIR_ENTRY_FILE;
                out_entry->size_bytes = (uint32_t)st.st_size;
            }
        } else {
            out_entry->type = Z63_DIR_ENTRY_FILE;
            out_entry->size_bytes = 0u;
        }
        return Z63_OK;
    }
    return Z63_ERR_IO; /* End of directory stream */
}

static z63_status_t sim_op_dir_close(int32_t dir_fd)
{
    if (g_active_sim == NULL || dir_fd <= 0 || (size_t)dir_fd >= Z63_SIM_MAX_DIRS) {
        return Z63_ERR_INVALID;
    }
    if (!g_active_sim->dirs[dir_fd].used) {
        return Z63_ERR_INVALID;
    }
    closedir((DIR *)g_active_sim->dirs[dir_fd].dirp);
    g_active_sim->dirs[dir_fd].used = 0;
    g_active_sim->dirs[dir_fd].dirp = NULL;
    g_active_sim->dirs[dir_fd].dir_full_path[0] = '\0';
    return Z63_OK;
}

static void sim_op_sleep_ms(uint32_t ms)
{
    if (g_active_sim != NULL) {
        g_active_sim->sim_uptime_ms += (uint64_t)ms;
    }
}

static uint64_t sim_op_uptime_ms(void)
{
    return (g_active_sim != NULL) ? g_active_sim->sim_uptime_ms : 0ULL;
}

static z63_status_t sim_op_ram_table_read(uint32_t table_id, uint32_t offset,
                                          void *out, size_t len)
{
    if (g_active_sim == NULL) return Z63_ERR_INVALID;
    return z63_runtime_ram_table_read(&g_active_sim->rt, table_id, offset, out, len);
}

static z63_status_t sim_op_ram_table_write(
    uint32_t table_id,
    uint32_t offset,
    const void *expected_orig,
    const void *new_data,
    size_t len
)
{
    if (g_active_sim == NULL) {
        return Z63_ERR_INVALID;
    }
    return z63_runtime_ram_table_write(
        &g_active_sim->rt,
        table_id,
        offset,
        expected_orig,
        new_data,
        len
    );
}

static z63_status_t sim_op_menu_register_item(const z63_menu_item_t *item)
{
    size_t i;

    if (g_active_sim == NULL || item == NULL || item->id == NULL || item->id[0] == '\0' ||
        item->label == NULL || item->label[0] == '\0') {
        return Z63_ERR_INVALID;
    }
    if (item->option_count == 1u || item->option_count > Z63_MENU_MAX_OPTIONS) {
        return Z63_ERR_INVALID;
    }
    if (item->option_count > 0u && item->current_value >= item->option_count) {
        return Z63_ERR_INVALID;
    }

    /* Update existing item if id already registered */
    for (i = 0u; i < g_active_sim->menu_item_count; i++) {
        if (strcmp(g_active_sim->menu_items[i].id, item->id) == 0) {
            g_active_sim->menu_items[i] = *item;
            return Z63_OK;
        }
    }

    if (g_active_sim->menu_item_count >= Z63_SIM_MAX_MENU_ITEMS) {
        return Z63_ERR_NOMEM;
    }
    g_active_sim->menu_items[g_active_sim->menu_item_count++] = *item;
    return Z63_OK;
}

static z63_status_t sim_op_menu_poll_event(z63_input_event_t *out_ev)
{
    if (g_active_sim == NULL || out_ev == NULL) {
        return Z63_ERR_INVALID;
    }
    if (g_active_sim->event_count == 0u) {
        memset(out_ev, 0, sizeof(*out_ev));
        out_ev->key = Z63_KEY_NONE;
        return Z63_ERR_BUSY;
    }
    *out_ev = g_active_sim->event_queue[g_active_sim->event_head];
    g_active_sim->event_head = (g_active_sim->event_head + 1u) % Z63_SIM_MAX_EVENTS;
    g_active_sim->event_count--;
    return Z63_OK;
}

static z63_status_t sim_op_luma(uint8_t *out,uint32_t mw,uint32_t mh,uint32_t *ow,uint32_t *oh)
{
    if(!g_active_sim||!out||!ow||!oh||!mw||!mh||mw>320||mh>240)return Z63_ERR_INVALID;
    *ow=*oh=0;
    uint32_t w=g_active_sim->live_w,h=g_active_sim->live_h;
    if(!g_active_sim->live_luma||!w||!h)return Z63_ERR_UNAVAILABLE;
    uint32_t dw=w<mw?w:mw,dh=(uint64_t)h*dw/w;
    if(dh>mh){dh=mh;dw=(uint64_t)w*dh/h;}
    if(!dw||!dh)return Z63_ERR_UNAVAILABLE;
    for(uint32_t y=0;y<dh;y++)for(uint32_t x=0;x<dw;x++)
        out[y*dw+x]=g_active_sim->live_luma[(y*(uint64_t)h/dh)*w+x*(uint64_t)w/dw];
    *ow=dw;*oh=dh;return Z63_OK;
}
static z63_status_t sim_op_periodic(void (*callback)(void *),void *ctx,uint32_t ms)
{
    if(!g_active_sim)return Z63_ERR_UNAVAILABLE;
    if(callback&&(ms<100||ms>60000))return Z63_ERR_INVALID;
    if(!callback){
        for(size_t i=0;i<g_active_sim->menu_item_count;){
            if(g_active_sim->menu_items[i].user_ctx!=ctx){i++;continue;}
            memmove(&g_active_sim->menu_items[i],&g_active_sim->menu_items[i+1],
                    (--g_active_sim->menu_item_count-i)*sizeof(g_active_sim->menu_items[0]));
        }
    }
    g_active_sim->periodic=callback;g_active_sim->periodic_ctx=ctx;g_active_sim->periodic_ms=ms;
    return Z63_OK;
}
static z63_status_t sim_op_overlay_get_fb(z63_fb_info_t *out_fb)
{
    if(g_active_sim&&!out_fb){
        memset(g_active_sim->fb.pixels,0,(size_t)g_active_sim->fb.stride_bytes*g_active_sim->fb.height);
        g_active_sim->clear_count++;return Z63_OK;
    }
    if (g_active_sim == NULL || out_fb == NULL || g_active_sim->fb.pixels == NULL) {
        return Z63_ERR_INVALID;
    }
    *out_fb = g_active_sim->fb;
    return Z63_OK;
}

static z63_status_t sim_op_overlay_commit(void)
{
    if (g_active_sim == NULL || g_active_sim->fb.pixels == NULL) {
        return Z63_ERR_INVALID;
    }
    g_active_sim->commit_count++;
    return Z63_OK;
}

static z63_status_t sim_op_sensor_get_orientation_deg(int32_t *out_deg)
{
    if (g_active_sim == NULL || out_deg == NULL) {
        return Z63_ERR_INVALID;
    }
    *out_deg = g_active_sim->orientation_deg;
    return Z63_OK;
}

static z63_status_t sim_op_sensor_get_horizon(int32_t *out_roll_mdeg, int32_t *out_pitch_mdeg)
{
    if (g_active_sim == NULL || out_roll_mdeg == NULL || out_pitch_mdeg == NULL) {
        return Z63_ERR_INVALID;
    }
    *out_roll_mdeg = g_active_sim->roll_mdeg;
    *out_pitch_mdeg = g_active_sim->pitch_mdeg;
    return Z63_OK;
}

static z63_status_t sim_op_sensor_get_rec_state(
    uint32_t *out_state,
    char *out_clip_rel_path,
    size_t path_cap
)
{
    if (g_active_sim == NULL || out_state == NULL) {
        return Z63_ERR_INVALID;
    }
    *out_state = g_active_sim->rec_state;
    if (out_clip_rel_path != NULL && path_cap > 0u) {
        snprintf(out_clip_rel_path, path_cap, "%s", g_active_sim->rec_clip_rel_path);
    }
    return Z63_OK;
}

static int32_t sim_op_media_pread(
    const char *dcim_rel_path,
    uint64_t offset,
    void *buf,
    size_t len
)
{
    char full_path[1024];
    z63_status_t st;
    FILE *fp;
    long file_sz;
    size_t avail, n;

    if (g_active_sim == NULL || dcim_rel_path == NULL || buf == NULL) {
        return Z63_ERR_INVALID;
    }
    st = resolve_dcim_media_path(g_active_sim, dcim_rel_path, full_path, sizeof(full_path));
    if (st != Z63_OK) {
        return (int32_t)st;
    }
    fp = fopen(full_path, "rb");
    if (fp == NULL) {
        return Z63_ERR_IO;
    }
    if (fseek(fp, 0L, SEEK_END) != 0) {
        fclose(fp);
        return Z63_ERR_IO;
    }
    file_sz = ftell(fp);
    if (file_sz < 0 || offset > (uint64_t)file_sz) {
        fclose(fp);
        return Z63_ERR_INVALID;
    }
    avail = (size_t)((uint64_t)file_sz - offset);
    if (len > avail) {
        len = avail;
    }
    if (len == 0u) {
        fclose(fp);
        return 0;
    }
    if (fseek(fp, (long)offset, SEEK_SET) != 0) {
        fclose(fp);
        return Z63_ERR_IO;
    }
    n = fread(buf, 1u, len, fp);
    fclose(fp);
    return (int32_t)n;
}

static z63_status_t sim_op_media_pwrite_cas(
    const char *dcim_rel_path,
    uint64_t offset,
    const void *expected_orig,
    const void *new_data,
    size_t len
)
{
    char full_path[1024];
    z63_status_t st;
    FILE *fp;
    long file_sz;
    uint8_t *cur_buf;

    if (g_active_sim == NULL || dcim_rel_path == NULL ||
        expected_orig == NULL || new_data == NULL || len == 0u || len > (64u * 1024u)) {
        return Z63_ERR_INVALID;
    }
    st = resolve_dcim_media_path(g_active_sim, dcim_rel_path, full_path, sizeof(full_path));
    if (st != Z63_OK) {
        return st;
    }
    fp = fopen(full_path, "r+b");
    if (fp == NULL) {
        return Z63_ERR_IO;
    }
    if (fseek(fp, 0L, SEEK_END) != 0) {
        fclose(fp);
        return Z63_ERR_IO;
    }
    file_sz = ftell(fp);
    /* Strictly forbid extending or altering file size */
    if (file_sz < 0 || offset > (uint64_t)file_sz || len > (size_t)((uint64_t)file_sz - offset)) {
        fclose(fp);
        return Z63_ERR_INVALID;
    }

    cur_buf = (uint8_t *)malloc(len);
    if (cur_buf == NULL) {
        fclose(fp);
        return Z63_ERR_NOMEM;
    }
    if (fseek(fp, (long)offset, SEEK_SET) != 0 || fread(cur_buf, 1u, len, fp) != len) {
        free(cur_buf);
        fclose(fp);
        return Z63_ERR_IO;
    }
    if (memcmp(cur_buf, expected_orig, len) != 0) {
        free(cur_buf);
        fclose(fp);
        return Z63_ERR_MISMATCH;
    }
    free(cur_buf);

    if (fseek(fp, (long)offset, SEEK_SET) != 0 || fwrite(new_data, 1u, len, fp) != len) {
        fclose(fp);
        return Z63_ERR_IO;
    }
    fflush(fp);
    fclose(fp);
    return Z63_OK;
}

/* ---------------- Public Simulator API ---------------- */

void z63_sim_activate(z63_host_sim_t *sim)
{
    g_active_sim = sim;
}

z63_status_t z63_sim_init(
    z63_host_sim_t *sim,
    const char *card_root,
    uint32_t fb_width,
    uint32_t fb_height,
    const uint8_t *fw_sha256
)
{
    char sub_dir[1024];
    uint32_t w, h;
    size_t fb_bytes;

    if (sim == NULL || card_root == NULL || card_root[0] == '\0') {
        return Z63_ERR_INVALID;
    }
    if (strlen(card_root) >= sizeof(sim->card_root)) {
        return Z63_ERR_INVALID;
    }

    memset(sim, 0, sizeof(*sim));
    snprintf(sim->card_root, sizeof(sim->card_root), "%s", card_root);

    if (fw_sha256 != NULL) {
        memcpy(sim->fw_sha256, fw_sha256, 32u);
    } else {
        memset(sim->fw_sha256, 0x11, 32u);
    }

    if (mkdir_if_missing(sim->card_root) != 0) {
        return Z63_ERR_IO;
    }
    snprintf(sub_dir, sizeof(sub_dir), "%s/Z63RT", sim->card_root);
    if (mkdir_if_missing(sub_dir) != 0) {
        return Z63_ERR_IO;
    }
    snprintf(sub_dir, sizeof(sub_dir), "%s/DCIM", sim->card_root);
    if (mkdir_if_missing(sub_dir) != 0) {
        return Z63_ERR_IO;
    }

    w = (fb_width == 0u) ? Z63_SIM_DEFAULT_FB_W : fb_width;
    h = (fb_height == 0u) ? Z63_SIM_DEFAULT_FB_H : fb_height;
    fb_bytes = (size_t)w * (size_t)h * 4u;
    sim->fb.pixels = (uint8_t *)calloc(1u, fb_bytes);
    if (sim->fb.pixels == NULL) {
        return Z63_ERR_NOMEM;
    }
    sim->fb.width = w;
    sim->fb.height = h;
    sim->fb.stride_bytes = w * 4u;
    sim->fb.pixel_format = Z63_PIXFMT_RGBA8888;

    sim->ops.log_write = sim_op_log_write;
    sim->ops.alloc_rw = sim_op_alloc_rw;
    sim->ops.free_rw = sim_op_free_rw;
    sim->ops.cache_sync_exec = sim_op_cache_sync_exec;
    sim->ops.file_open = sim_op_file_open;
    sim->ops.file_read = sim_op_file_read;
    sim->ops.file_write = sim_op_file_write;
    sim->ops.file_close = sim_op_file_close;
    sim->ops.sleep_ms = sim_op_sleep_ms;
    sim->ops.uptime_ms = sim_op_uptime_ms;
    sim->ops.ram_table_write = sim_op_ram_table_write;
    sim->ops.ram_table_read = sim_op_ram_table_read;
    sim->ops.file_seek = sim_op_file_seek;
    sim->ops.dir_open = sim_op_dir_open;
    sim->ops.dir_read = sim_op_dir_read;
    sim->ops.dir_close = sim_op_dir_close;
    sim->ops.menu_register_item = sim_op_menu_register_item;
    sim->ops.menu_poll_event = sim_op_menu_poll_event;
    sim->ops.overlay_get_fb = sim_op_overlay_get_fb;
    sim->ops.overlay_commit = sim_op_overlay_commit;
    sim->ops.liveview_read_luma = sim_op_luma;
    sim->ops.task_poll_register = sim_op_periodic;
    sim->ops.sensor_get_orientation_deg = sim_op_sensor_get_orientation_deg;
    sim->ops.sensor_get_horizon = sim_op_sensor_get_horizon;
    sim->ops.sensor_get_rec_state = sim_op_sensor_get_rec_state;
    sim->ops.media_pread = sim_op_media_pread;
    sim->ops.media_pwrite_cas = sim_op_media_pwrite_cas;

    z63_runtime_init(
        &sim->rt,
        sim->fw_sha256,
        Z63_SIM_ALL_CAPS,
        &sim->ops,
        sim->tables,
        sim->table_count
    );
    g_active_sim = sim;
    return Z63_OK;
}

void z63_sim_destroy(z63_host_sim_t *sim)
{
    size_t i;

    if (sim == NULL) {
        return;
    }
    for (i = 1u; i < Z63_SIM_MAX_FDS; i++) {
        if (sim->files[i].used && sim->files[i].fp != NULL) {
            fclose((FILE *)sim->files[i].fp);
            sim->files[i].used = 0;
            sim->files[i].fp = NULL;
        }
    }
    for (i = 1u; i < Z63_SIM_MAX_DIRS; i++) {
        if (sim->dirs[i].used && sim->dirs[i].dirp != NULL) {
            closedir((DIR *)sim->dirs[i].dirp);
            sim->dirs[i].used = 0;
            sim->dirs[i].dirp = NULL;
        }
    }
    if (sim->fb.pixels != NULL) {
        free(sim->fb.pixels);
        sim->fb.pixels = NULL;
    }
    if (g_active_sim == sim) {
        g_active_sim = NULL;
    }
}

z63_status_t z63_sim_register_ram_table(
    z63_host_sim_t *sim,
    uint32_t table_id,
    uint8_t *base,
    uint32_t size,
    uint32_t flags
)
{
    if (sim == NULL || base == NULL || size == 0u) {
        return Z63_ERR_INVALID;
    }
    if (sim->table_count >= Z63_SIM_MAX_TABLES) {
        return Z63_ERR_NOMEM;
    }
    sim->tables[sim->table_count].table_id = table_id;
    sim->tables[sim->table_count].base = base;
    sim->tables[sim->table_count].size = size;
    sim->tables[sim->table_count].flags = flags;
    sim->table_count++;
    sim->rt.tables = sim->tables;
    sim->rt.table_count = sim->table_count;
    return Z63_OK;
}

z63_status_t z63_sim_push_key(
    z63_host_sim_t *sim,
    uint32_t key,
    uint32_t pressed,
    uint64_t timestamp_ms
)
{
    if (sim == NULL) {
        return Z63_ERR_INVALID;
    }
    if (sim->event_count >= Z63_SIM_MAX_EVENTS) {
        return Z63_ERR_BUSY;
    }
    sim->event_queue[sim->event_tail].key = key;
    sim->event_queue[sim->event_tail].pressed = pressed;
    sim->event_queue[sim->event_tail].timestamp_ms = timestamp_ms;
    sim->event_tail = (sim->event_tail + 1u) % Z63_SIM_MAX_EVENTS;
    sim->event_count++;
    return Z63_OK;
}

void z63_sim_set_orientation(z63_host_sim_t *sim, int32_t orientation_deg)
{
    if (sim != NULL) {
        sim->orientation_deg = orientation_deg;
    }
}

void z63_sim_set_horizon(z63_host_sim_t *sim, int32_t roll_mdeg, int32_t pitch_mdeg)
{
    if (sim != NULL) {
        sim->roll_mdeg = roll_mdeg;
        sim->pitch_mdeg = pitch_mdeg;
    }
}

void z63_sim_set_rec_state(z63_host_sim_t *sim, uint32_t state, const char *clip_rel_path)
{
    if (sim != NULL) {
        sim->rec_state = state;
        if (clip_rel_path != NULL) {
            snprintf(sim->rec_clip_rel_path, sizeof(sim->rec_clip_rel_path), "%s", clip_rel_path);
        } else {
            sim->rec_clip_rel_path[0] = '\0';
        }
    }
}

z63_status_t z63_sim_render_menu(z63_host_sim_t *sim, const char *title)
{
    if (sim == NULL || sim->fb.pixels == NULL) {
        return Z63_ERR_INVALID;
    }
    return z63_fb_draw_menu_panel(
        &sim->fb,
        title,
        sim->menu_items,
        sim->menu_item_count,
        sim->menu_selected_idx
    );
}

z63_status_t z63_sim_export_ppm(const z63_host_sim_t *sim, const char *ppm_path)
{
    FILE *fp;
    uint8_t *rgb_row;
    uint32_t x, y;

    if (sim == NULL || ppm_path == NULL || ppm_path[0] == '\0' ||
        sim->fb.pixels == NULL || sim->fb.width == 0u || sim->fb.height == 0u) {
        return Z63_ERR_INVALID;
    }
    ensure_parent_dirs(ppm_path);
    fp = fopen(ppm_path, "wb");
    if (fp == NULL) {
        return Z63_ERR_IO;
    }
    if (fprintf(fp, "P6\n%u %u\n255\n", (unsigned)sim->fb.width, (unsigned)sim->fb.height) < 0) {
        fclose(fp);
        return Z63_ERR_IO;
    }
    rgb_row = (uint8_t *)malloc((size_t)sim->fb.width * 3u);
    if (rgb_row == NULL) {
        fclose(fp);
        return Z63_ERR_NOMEM;
    }
    for (y = 0u; y < sim->fb.height; y++) {
        const uint8_t *src = sim->fb.pixels + (size_t)y * sim->fb.stride_bytes;
        uint8_t *dst = rgb_row;
        for (x = 0u; x < sim->fb.width; x++) {
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            src += 4u;
            dst += 3u;
        }
        if (fwrite(rgb_row, 1u, (size_t)sim->fb.width * 3u, fp) != (size_t)sim->fb.width * 3u) {
            free(rgb_row);
            fclose(fp);
            return Z63_ERR_IO;
        }
    }
    free(rgb_row);
    fclose(fp);
    return Z63_OK;
}
