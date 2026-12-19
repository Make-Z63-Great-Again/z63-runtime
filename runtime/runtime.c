#include "runtime.h"
#include "z63_mem.h"

static void ble_ops_init(z63_ble_ops_t *);

#define Z63_KNOWN_CAPS (ZMOD_CAP_LOG | ZMOD_CAP_MEM | ZMOD_CAP_CARD_FS | ZMOD_CAP_TASKS | \
                        ZMOD_CAP_UI_MENU | ZMOD_CAP_OVERLAY | ZMOD_CAP_RAM_TABLE | \
                        ZMOD_CAP_SENSOR | ZMOD_CAP_MEDIA_META | ZMOD_CAP_BLE)

static z63_status_t deny_log(uint32_t l, const char *t, const char *m) { (void)l; (void)t; (void)m; return Z63_ERR_DENIED; }
static void *deny_alloc(size_t s, size_t a) { (void)s; (void)a; return NULL; }
static void deny_free(void *p) { (void)p; }
static void deny_sync(void *a, size_t s) { (void)a; (void)s; }
static int32_t deny_open(const char *p, uint32_t m) { (void)p; (void)m; return Z63_ERR_DENIED; }
static int32_t deny_read(int32_t fd, void *b, size_t n) { (void)fd; (void)b; (void)n; return Z63_ERR_DENIED; }
static int32_t deny_write(int32_t fd, const void *b, size_t n) { (void)fd; (void)b; (void)n; return Z63_ERR_DENIED; }
static z63_status_t deny_close(int32_t fd) { (void)fd; return Z63_ERR_DENIED; }
static void deny_sleep(uint32_t ms) { (void)ms; }
static uint64_t deny_uptime(void) { return 0; }
static z63_status_t deny_ram(uint32_t id, uint32_t off, const void *e, const void *n, size_t l)
{
    (void)id; (void)off; (void)e; (void)n; (void)l;
    return Z63_ERR_DENIED;
}
static z63_status_t deny_ram_read(uint32_t id, uint32_t off, void *out, size_t len)
{
    (void)id; (void)off; (void)out; (void)len;
    return Z63_ERR_DENIED;
}
static int64_t deny_seek(int32_t fd, int64_t off, uint32_t w) { (void)fd; (void)off; (void)w; return Z63_ERR_DENIED; }
static int32_t deny_dir_open(const char *p) { (void)p; return Z63_ERR_DENIED; }
static z63_status_t deny_dir_read(int32_t d, z63_dir_entry_t *e) { (void)d; (void)e; return Z63_ERR_DENIED; }
static z63_status_t deny_dir_close(int32_t d) { (void)d; return Z63_ERR_DENIED; }
static z63_status_t deny_menu_reg(const z63_menu_item_t *it) { (void)it; return Z63_ERR_DENIED; }
static z63_status_t deny_menu_poll(z63_input_event_t *ev) { (void)ev; return Z63_ERR_DENIED; }
static z63_status_t deny_ov_get(z63_fb_info_t *fb) { (void)fb; return Z63_ERR_DENIED; }
static z63_status_t deny_ov_commit(void) { return Z63_ERR_DENIED; }
static z63_status_t deny_orient(int32_t *deg) { (void)deg; return Z63_ERR_DENIED; }
static z63_status_t deny_horizon(int32_t *r, int32_t *p) { (void)r; (void)p; return Z63_ERR_DENIED; }
static z63_status_t deny_rec(uint32_t *st, char *p, size_t c) { (void)st; (void)p; (void)c; return Z63_ERR_DENIED; }
static int32_t deny_media_pread(const char *p, uint64_t o, void *b, size_t l) { (void)p; (void)o; (void)b; (void)l; return Z63_ERR_DENIED; }
static z63_status_t deny_media_pwrite(const char *p, uint64_t o, const void *e, const void *n, size_t l)
{
    (void)p; (void)o; (void)e; (void)n; (void)l;
    return Z63_ERR_DENIED;
}

void z63_runtime_init(z63_runtime_t *rt, const uint8_t *fw_sha256, uint64_t available_caps,
                      const z63_host_ops_t *host, z63_ram_table_t *tables, size_t table_count)
{
    memset(rt, 0, sizeof(*rt));
    ble_ops_init(&rt->ble_ops);
    rt->fw_sha256 = fw_sha256;
    rt->available_caps = available_caps & Z63_KNOWN_CAPS;
    if (host != NULL) {
        rt->host = *host;
    }
    rt->tables = tables;
    rt->table_count = tables != NULL ? table_count : 0;
}

z63_status_t z63_runtime_build_api(z63_runtime_t *rt, uint64_t required_caps, z63_api_t *out)
{
    const z63_host_ops_t *h;
    uint64_t g;

    if (rt == NULL || out == NULL) {
        return Z63_ERR_INVALID;
    }
    if ((required_caps & ~Z63_KNOWN_CAPS) != 0 || (required_caps & ~rt->available_caps) != 0) {
        return Z63_ERR_DENIED;
    }
    g = required_caps;
    h = &rt->host;
    memset(out, 0, sizeof(*out));
    out->abi_version = ZMOD_ABI_VERSION_1;
    out->struct_size = (uint32_t)sizeof(*out);
    out->caps = g;
    out->ble = &rt->ble_ops;
    out->fw_sha256 = rt->fw_sha256;

    out->log_write = ((g & ZMOD_CAP_LOG) && h->log_write) ? h->log_write : deny_log;
    out->alloc_rw = ((g & ZMOD_CAP_MEM) && h->alloc_rw) ? h->alloc_rw : deny_alloc;
    out->free_rw = ((g & ZMOD_CAP_MEM) && h->free_rw) ? h->free_rw : deny_free;
    out->cache_sync_exec = ((g & ZMOD_CAP_MEM) && h->cache_sync_exec) ? h->cache_sync_exec : deny_sync;
    out->file_open = ((g & ZMOD_CAP_CARD_FS) && h->file_open) ? h->file_open : deny_open;
    out->file_read = ((g & ZMOD_CAP_CARD_FS) && h->file_read) ? h->file_read : deny_read;
    out->file_write = ((g & ZMOD_CAP_CARD_FS) && h->file_write) ? h->file_write : deny_write;
    out->file_close = ((g & ZMOD_CAP_CARD_FS) && h->file_close) ? h->file_close : deny_close;
    out->sleep_ms = ((g & ZMOD_CAP_TASKS) && h->sleep_ms) ? h->sleep_ms : deny_sleep;
    out->uptime_ms = ((g & ZMOD_CAP_TASKS) && h->uptime_ms) ? h->uptime_ms : deny_uptime;
    out->ram_table_write = ((g & ZMOD_CAP_RAM_TABLE) && h->ram_table_write) ? h->ram_table_write : deny_ram;
    out->file_seek = ((g & ZMOD_CAP_CARD_FS) && h->file_seek) ? h->file_seek : deny_seek;
    out->dir_open = ((g & ZMOD_CAP_CARD_FS) && h->dir_open) ? h->dir_open : deny_dir_open;
    out->dir_read = ((g & ZMOD_CAP_CARD_FS) && h->dir_read) ? h->dir_read : deny_dir_read;
    out->dir_close = ((g & ZMOD_CAP_CARD_FS) && h->dir_close) ? h->dir_close : deny_dir_close;
    out->menu_register_item = ((g & ZMOD_CAP_UI_MENU) && h->menu_register_item) ? h->menu_register_item : deny_menu_reg;
    out->menu_poll_event = ((g & ZMOD_CAP_UI_MENU) && h->menu_poll_event) ? h->menu_poll_event : deny_menu_poll;
    out->overlay_get_fb = ((g & ZMOD_CAP_OVERLAY) && h->overlay_get_fb) ? h->overlay_get_fb : deny_ov_get;
    out->overlay_commit = ((g & ZMOD_CAP_OVERLAY) && h->overlay_commit) ? h->overlay_commit : deny_ov_commit;
    out->sensor_get_orientation_deg = ((g & ZMOD_CAP_SENSOR) && h->sensor_get_orientation_deg) ? h->sensor_get_orientation_deg : deny_orient;
    out->sensor_get_horizon = ((g & ZMOD_CAP_SENSOR) && h->sensor_get_horizon) ? h->sensor_get_horizon : deny_horizon;
    out->sensor_get_rec_state = ((g & ZMOD_CAP_SENSOR) && h->sensor_get_rec_state) ? h->sensor_get_rec_state : deny_rec;
    out->media_pread = ((g & ZMOD_CAP_MEDIA_META) && h->media_pread) ? h->media_pread : deny_media_pread;
    out->media_pwrite_cas = ((g & ZMOD_CAP_MEDIA_META) && h->media_pwrite_cas) ? h->media_pwrite_cas : deny_media_pwrite;

    out->ram_table_read = ((g & ZMOD_CAP_RAM_TABLE) && h->ram_table_read) ? h->ram_table_read : deny_ram_read;

    /* NULL means unavailable in the optional tail. Persist is additionally gated
     * by CARD_FS: the caller must have the ability to make a verified backup. */
    if ((g & (ZMOD_CAP_RAM_TABLE | ZMOD_CAP_UI_MENU)) ==
        (ZMOD_CAP_RAM_TABLE | ZMOD_CAP_UI_MENU)) out->language_refresh = h->language_refresh;
    if (g & ZMOD_CAP_RAM_TABLE) {
        out->snor_rec8_info = h->snor_rec8_info;
        out->snor_rec8_read = h->snor_rec8_read;
        if (g & ZMOD_CAP_CARD_FS) out->snor_rec8_persist_flag = h->snor_rec8_persist_flag;
    }
    if (g & ZMOD_CAP_BLE) {
        z63_status_t st = z63_runtime_ble_bind(rt, g, out);
        if (st != Z63_OK) return st;
    }
    if ((g & (ZMOD_CAP_CARD_FS | ZMOD_CAP_OVERLAY)) ==
        (ZMOD_CAP_CARD_FS | ZMOD_CAP_OVERLAY)) {
        out->nor_read = h->nor_read;
        out->nand_read = h->nand_read;
        if (g & ZMOD_CAP_UI_MENU) out->menu_defer = h->menu_defer;
    }
    if (g & ZMOD_CAP_OVERLAY) {
        out->liveview_read_luma = h->liveview_read_luma;
    }
    if (g & ZMOD_CAP_UI_MENU) out->task_poll_register = h->task_poll_register;
    rt->active_caps = g;
    return Z63_OK;
}

z63_status_t z63_runtime_ram_table_write(z63_runtime_t *rt, uint32_t table_id, uint32_t offset,
                                         const void *expected_orig, const void *new_data, size_t len)
{
    size_t i;
    const z63_ram_table_t *t = NULL;

    if (rt == NULL || expected_orig == NULL || new_data == NULL || len == 0) {
        return Z63_ERR_INVALID;
    }
    if ((rt->active_caps & ZMOD_CAP_RAM_TABLE) == 0) {
        return Z63_ERR_DENIED;
    }
    for (i = 0; i < rt->table_count; i++) {
        if (rt->tables[i].table_id == table_id) {
            t = &rt->tables[i];
            break;
        }
    }
    if (t == NULL || t->base == NULL || (t->flags & Z63_RT_TABLE_WRITABLE) == 0) {
        return Z63_ERR_DENIED;
    }
    if (offset > t->size || len > (size_t)(t->size - offset)) {
        return Z63_ERR_INVALID;
    }
    if (memcmp(t->base + offset, expected_orig, len) != 0) {
        return Z63_ERR_MISMATCH;
    }
    memmove(t->base + offset, new_data, len);
    return Z63_OK;
}

z63_status_t z63_runtime_ram_table_read(z63_runtime_t *rt, uint32_t table_id,
                                        uint32_t offset, void *out, size_t len)
{
    size_t i;
    if (rt == NULL || out == NULL || len == 0u) return Z63_ERR_INVALID;
    if ((rt->active_caps & ZMOD_CAP_RAM_TABLE) == 0u) return Z63_ERR_DENIED;
    for (i = 0u; i < rt->table_count; i++) {
        const z63_ram_table_t *t = &rt->tables[i];
        if (t->table_id != table_id || t->base == NULL) continue;
        if (offset > t->size || len > (size_t)(t->size - offset)) return Z63_ERR_INVALID;
        memcpy(out, t->base + offset, len);
        return Z63_OK;
    }
    return Z63_ERR_DENIED;
}

static z63_status_t ble_auth(void *token, z63_ble_session_t **out)
{
    z63_ble_session_t *s = token;
    if (!s || !s->live || !(s->caps & ZMOD_CAP_BLE)) return Z63_ERR_DENIED;
    *out = s;
    return Z63_OK;
}
static z63_status_t ble_adv_set(void *token, const z63_ble_adv_req_t *req)
{
    z63_ble_session_t *s;
    z63_status_t st = ble_auth(token, &s);
    z63_ble_adv_req_t copy;
    if (st) return st;
    if (!req || req->struct_size != sizeof(*req) || req->flags || req->reserved ||
        !req->payload_len || req->payload_len > Z63_BLE_ADV_MAX ||
        req->interval_us < 20000 || req->interval_us > 10240000 || req->interval_us % 625)
        return Z63_ERR_INVALID;
    z63_runtime_t *rt = s->runtime;
    if (!rt->ble_backend.adv_set || !rt->ble_backend.adv_stop) return Z63_ERR_UNSUPPORTED;
    if (rt->ble_adv_owner && rt->ble_adv_owner != s) return Z63_ERR_BUSY;
    copy = *req;
    st = rt->ble_backend.adv_set(rt->ble_backend.ctx, &copy);
    if (!st) rt->ble_adv_owner = s;
    return st;
}
static z63_status_t ble_adv_stop(void *token)
{
    z63_ble_session_t *s;
    z63_status_t st = ble_auth(token, &s);
    if (st) return st;
    z63_runtime_t *rt = s->runtime;
    if (!rt->ble_backend.adv_stop) return Z63_ERR_UNSUPPORTED;
    if (rt->ble_adv_owner && rt->ble_adv_owner != s) return Z63_ERR_BUSY;
    if (!rt->ble_adv_owner) return Z63_OK;
    st = rt->ble_backend.adv_stop(rt->ble_backend.ctx);
    if (!st) rt->ble_adv_owner = NULL;
    return st;
}
static unsigned ble_listeners(const z63_runtime_t *rt)
{
    unsigned n = 0;
    for (unsigned i = 0; i < Z63_BLE_SESSIONS; ++i) n += rt->ble_sessions[i].handle != 0;
    return n;
}
static z63_status_t ble_scan_register(void *token, const z63_ble_scan_filter_t *f,
                                      z63_ble_handle_t *handle)
{
    z63_ble_session_t *s;
    z63_status_t st = ble_auth(token, &s);
    if (st) return st;
    if (!f || !handle || f->struct_size != sizeof(*f) || f->reserved ||
        f->addr_type > 3 || (f->flags & ~Z63_BLE_FILTER_ANY)) return Z63_ERR_INVALID;
    z63_runtime_t *rt = s->runtime;
    if (!rt->ble_backend.observe || !rt->ble_backend.unobserve) return Z63_ERR_UNSUPPORTED;
    if (s->handle) return Z63_ERR_BUSY;
    if (rt->ble_generation == UINT32_MAX) return Z63_ERR_BUSY;
    if (!ble_listeners(rt)) {
        st = rt->ble_backend.observe(rt->ble_backend.ctx);
        if (st) return st;
    }
    s->filter = *f;
    s->queued = s->sequence = s->dropped = 0;
    s->handle = ++rt->ble_generation;
    *handle = s->handle;
    return Z63_OK;
}
static z63_status_t ble_scan_unregister(void *token, z63_ble_handle_t handle)
{
    z63_ble_session_t *s;
    z63_status_t st = ble_auth(token, &s);
    if (st) return st;
    if (!handle || s->handle != handle) return Z63_ERR_INVALID;
    if (ble_listeners(s->runtime) == 1) {
        st = s->runtime->ble_backend.unobserve(s->runtime->ble_backend.ctx);
        if (st) return st;
    }
    s->handle = s->queued = 0;
    return Z63_OK;
}
static z63_status_t ble_scan_read(void *token, z63_ble_handle_t handle,
                                 z63_ble_report_t *out, uint32_t capacity, uint32_t *count)
{
    z63_ble_session_t *s;
    z63_status_t st = ble_auth(token, &s);
    if (st) return st;
    if (!handle || handle != s->handle || !out || !count || !capacity || capacity > 16)
        return Z63_ERR_INVALID;
    uint32_t n = capacity < s->queued ? capacity : s->queued;
    memcpy(out, s->reports, n * sizeof(*out));
    s->queued -= n;
    memmove(s->reports, s->reports + n, s->queued * sizeof(*out));
    *count = n;
    return Z63_OK;
}
static void ble_ops_init(z63_ble_ops_t *ops)
{
    ops->struct_size = sizeof(*ops);
    ops->abi_version = Z63_BLE_ABI_V1;
    ops->adv_set = ble_adv_set;
    ops->adv_stop = ble_adv_stop;
    ops->scan_register = ble_scan_register;
    ops->scan_unregister = ble_scan_unregister;
    ops->scan_read = ble_scan_read;
}
z63_status_t z63_runtime_ble_bind(z63_runtime_t *rt, uint64_t caps, z63_api_t *api)
{
    if (!rt || !api) return Z63_ERR_INVALID;
    if (!(caps & ZMOD_CAP_BLE)) return Z63_ERR_DENIED;
    for (unsigned i = 0; i < Z63_BLE_SESSIONS; ++i) {
        z63_ble_session_t *s = &rt->ble_sessions[i];
        if (s->runtime) continue;
        s->runtime = rt;
        s->caps = caps;
        s->live = 1;
        api->ble = &rt->ble_ops;
        api->ble_session = s;
        return Z63_OK;
    }
    return Z63_ERR_NOMEM;
}
z63_status_t z63_runtime_unload_api(z63_api_t *api)
{
    if (!api) return Z63_ERR_INVALID;
    if (!api->ble_session) return Z63_OK;
    z63_ble_session_t *s = api->ble_session;
    if (!s->live) return Z63_OK;
    z63_status_t st;
    if (s->runtime->ble_adv_owner == s) {
        st = ble_adv_stop(s);
        if (st) return st;
    }
    if (s->handle) {
        st = ble_scan_unregister(s, s->handle);
        if (st) return st;
    }
    s->live = 0;
    return Z63_OK;
}
void z63_runtime_ble_dispatch(z63_runtime_t *rt, const z63_ble_report_t *report)
{
    if (!rt || !report || report->ad_len > 31 || report->addr_type > 3 || report->event_type > 4) return;
    for (unsigned i = 0; i < Z63_BLE_SESSIONS; ++i) {
        z63_ble_session_t *s = &rt->ble_sessions[i];
        if (!s->live || !s->handle) continue;
        if (!(s->filter.flags & Z63_BLE_FILTER_ANY) &&
            (memcmp(s->filter.addr, report->addr, 6) || s->filter.addr_type != report->addr_type)) continue;
        if (s->queued == Z63_BLE_QUEUE) {
            --s->queued;
            memmove(s->reports, s->reports + 1, s->queued * sizeof(*report));
            if (s->dropped != UINT32_MAX) ++s->dropped;
        }
        z63_ble_report_t *r = &s->reports[s->queued++];
        memset(r, 0, sizeof(*r));
        r->timestamp_us = report->timestamp_us;
        if (++s->sequence == 0) ++s->sequence;
        r->sequence = s->sequence;
        r->dropped = s->dropped;
        memcpy(r->addr, report->addr, 6);
        r->addr_type = report->addr_type;
        r->event_type = report->event_type;
        r->rssi_dbm = report->rssi_dbm;
        r->ad_len = report->ad_len;
        memcpy(r->ad, report->ad, r->ad_len);
    }
}
