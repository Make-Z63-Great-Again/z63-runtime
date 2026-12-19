#include "grid_unlock.h"

static const char *const labels[] = {
    "3×3", "4×4", "2.35:1", "1.85:1", "5:4", "4:3", "1:1", "16:9", "90%"
};
static const char *const ids[] = {"grid.photo", "grid.video"};
static const char *const titles[] = {"拍照参考线", "视频参考线"};
static const unsigned modes[] = {0, 1};
static const z63_api_t *services;
static unsigned changing;
static uint32_t selected_value(uint32_t mode){
    z63_grid_record_t record;
    if(mode>1||services->ram_table_read(Z63_TABLE_GRID_UNLOCK,0,&record,sizeof(record))!=Z63_OK||!z63_grid_valid(&record))return UINT32_MAX;
    return (record.selections>>(mode*8))&255;
}
static z63_status_t register_native(void){
    if(services->struct_size<offsetof(z63_api_t,grid_ui_register)+sizeof(services->grid_ui_register)||!services->grid_ui_register)return Z63_OK;
    static const uint32_t photo[]={0,1,UINT32_MAX,UINT32_MAX,2,UINT32_MAX,3,4,UINT32_MAX};
    static const uint32_t video[]={0,1,2,3,UINT32_MAX,4,5,UINT32_MAX,6};
    static const uint32_t geometry[]={0,1,2,3,4,5,6,7,8};
    const z63_grid_ui_registration_t registration={sizeof(registration),{"grid.photo","grid.video"},labels,9,{photo,video},geometry,selected_value};
    return services->grid_ui_register(&registration);
}

static z63_status_t read_record(const z63_api_t *api, z63_grid_record_t *record)
{
    z63_status_t rc = api->ram_table_read(Z63_TABLE_GRID_UNLOCK, 0, record, sizeof(*record));
    return rc == Z63_OK && !z63_grid_valid(record) ? Z63_ERR_MISMATCH : rc;
}

static z63_status_t replace(const z63_api_t *api, const z63_grid_record_t *old,
                            const z63_grid_record_t *next)
{
    return api->ram_table_write(Z63_TABLE_GRID_UNLOCK, 0, old, next, sizeof(*old));
}

static z63_status_t load_config(const z63_api_t *api, z63_grid_record_t *record)
{
    char buf[17];
    const char format[] = "photo=0\nvideo=0\n";
    int32_t fd = api->file_open(Z63_GRID_CONFIG_PATH, Z63_O_RDONLY);
    if (fd < 0) {
        if (fd == (int32_t)Z63_ERR_DENIED)
            return Z63_ERR_DENIED;
        record->selections = 0u;
        record->crc32 = z63_grid_crc(0u);
        return Z63_OK;
    }

    int32_t count = api->file_read(fd, buf, sizeof(buf));
    if (api->file_close(fd) != Z63_OK || count < 0)
        return Z63_ERR_IO;
    if (count != 16)
        return Z63_ERR_INVALID;

    for (unsigned i = 0; i < 16; ++i) {
        if (i == 6 || i == 14) {
            if (buf[i] < '0' || buf[i] > '8')
                return Z63_ERR_INVALID;
        } else if (buf[i] != format[i]) {
            return Z63_ERR_INVALID;
        }
    }
    record->selections = (uint32_t)(buf[6] - '0') | (uint32_t)(buf[14] - '0') << 8;
    record->crc32 = z63_grid_crc(record->selections);
    return Z63_OK;
}

static z63_status_t save_config(const z63_api_t *api, const z63_grid_record_t *record)
{
    char buf[] = "photo=0\nvideo=0\n";
    buf[6] = (char)('0' + (record->selections & 0xffu));
    buf[14] = (char)('0' + (record->selections >> 8));
    int32_t fd = api->file_open(Z63_GRID_CONFIG_PATH, Z63_O_WRONLY | Z63_O_CREAT | Z63_O_TRUNC);
    if (fd < 0)
        return fd;

    int32_t count = api->file_write(fd, buf, sizeof(buf) - 1u);
    z63_status_t rc = api->file_close(fd);
    return count == (int32_t)(sizeof(buf) - 1u) && rc == Z63_OK ? Z63_OK : Z63_ERR_IO;
}

static z63_status_t register_mode(unsigned mode, uint32_t value);

static void change(uint32_t value, void *ctx)
{
    if (value >= Z63_GRID_COUNT || __atomic_exchange_n(&changing, 1u, __ATOMIC_ACQUIRE))
        return;

    unsigned mode = *(const unsigned *)ctx;
    unsigned shift = mode * 8u;
    z63_grid_record_t old, next;
    const z63_api_t *api = services;
    z63_status_t rc = read_record(api, &old);
    if (rc == Z63_OK) {
        next.selections = (old.selections & ~(0xffu << shift)) | (value << shift);
        next.crc32 = z63_grid_crc(next.selections);
        if (next.selections != old.selections) {
            rc = replace(api, &old, &next);
            if (rc == Z63_OK) {
                rc = save_config(api, &next);
                if (rc != Z63_OK) {
                    if (replace(api, &next, &old) == Z63_OK)
                        (void)save_config(api, &old);
                }
            }
        }
        if (rc == Z63_OK)
            rc = register_mode(mode, value);
    }
    if (rc != Z63_OK)
        (void)api->log_write(3, "grid_unlock", "Grid change failed");
    __atomic_store_n(&changing, 0u, __ATOMIC_RELEASE);
}

static z63_status_t register_mode(unsigned mode, uint32_t value)
{
    const z63_menu_item_t item = {
        .id = ids[mode], .label = titles[mode], .option_count = Z63_GRID_COUNT,
        .current_value = value, .option_labels = labels, .on_change = change,
        .user_ctx = (void *)&modes[mode]
    };
    return services->menu_register_item(&item);
}

int z63_grid_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    (void)ctx;
    if (!api || api->abi_version < ZMOD_ABI_VERSION_1)
        return Z63_ERR_UNSUPPORTED;
    if (api->struct_size < offsetof(z63_api_t, ram_table_read) + sizeof(api->ram_table_read) ||
        (api->caps & Z63_GRID_CAPS) != Z63_GRID_CAPS || !api->log_write ||
        !api->ram_table_read || !api->ram_table_write || !api->menu_register_item ||
        !api->file_open || !api->file_read || !api->file_write || !api->file_close)
        return Z63_ERR_DENIED;

    z63_grid_record_t old, next;
    if(api->struct_size>=offsetof(z63_api_t,session_record_define)+sizeof(api->session_record_define)&&api->session_record_define){
        const z63_grid_record_t baseline={0,z63_grid_crc(0)};
        z63_status_t defined=api->session_record_define(Z63_TABLE_GRID_UNLOCK,&baseline,sizeof(baseline));
        if(defined!=Z63_OK&&defined!=Z63_ERR_BUSY)return defined;
    }
    z63_status_t rc = read_record(api, &old);
    if (rc == Z63_OK)
        rc = load_config(api, &next);
    if (rc == Z63_OK)
        rc = replace(api, &old, &next);
    if (rc != Z63_OK)
        return rc;

    services = api;
    rc = register_mode(0, next.selections & 0xffu);
    if (rc == Z63_OK)
        rc = register_mode(1, next.selections >> 8);
    if(rc==Z63_OK)rc=register_native();
    if (rc != Z63_OK)
        (void)replace(api, &next, &old);
    return rc;
}

#ifndef Z63_GRID_HOST_TEST
int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    return z63_grid_entry(api, ctx);
}
#endif
