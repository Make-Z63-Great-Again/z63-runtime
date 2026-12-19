#include "grid_unlock.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static char config[17] = "photo=0\nvideo=0\n";
static z63_grid_record_t table;
static z63_menu_item_t menus[2];
static unsigned reject_cas, short_write, failures, native_calls;
static uint32_t (*native_selected)(uint32_t);
static z63_status_t native_register(const z63_grid_ui_registration_t *r){
    assert(r->struct_size==sizeof(*r)&&r->count==9);
    assert(!strcmp(r->menu_ids[0],"grid.photo")&&!strcmp(r->menu_ids[1],"grid.video"));
    for(unsigned mode=0;mode<2;mode++){
        unsigned stock=0;
        for(unsigned i=0;i<r->count;i++){
            assert(r->preview_kind[i]==i&&r->labels[i][0]);
            assert(r->stock_rows[mode][i]==(z63_grid_is_stock(mode,i)?stock++:UINT32_MAX));
        }
    }
    native_selected=r->get_selected;++native_calls;return Z63_OK;
}

static z63_status_t read_table(uint32_t id, uint32_t offset, void *out, size_t length)
{
    assert(id == Z63_TABLE_GRID_UNLOCK && offset == 0 && length == sizeof(table));
    memcpy(out, &table, length);
    return Z63_OK;
}

static z63_status_t write_table(uint32_t id, uint32_t offset, const void *old,
                                const void *next, size_t length)
{
    assert(id == Z63_TABLE_GRID_UNLOCK && offset == 0 && length == sizeof(table));
    assert(z63_grid_valid(next));
    if (reject_cas || memcmp(old, &table, length))
        return Z63_ERR_MISMATCH;
    memcpy(&table, next, length);
    return Z63_OK;
}

static int32_t open_config(const char *path, uint32_t mode)
{
    assert(strcmp(path, Z63_GRID_CONFIG_PATH) == 0);
    if (mode == Z63_O_RDONLY)
        return 1;
    assert(mode == (Z63_O_WRONLY | Z63_O_CREAT | Z63_O_TRUNC));
    memset(config, 0, sizeof(config));
    return 2;
}

static int32_t read_config(int32_t fd, void *buf, size_t length)
{
    assert(fd == 1 && length == sizeof(config));
    memcpy(buf, config, sizeof(config) - 1u);
    return sizeof(config) - 1u;
}

static int32_t write_config(int32_t fd, const void *buf, size_t length)
{
    assert(fd == 2 && length == sizeof(config) - 1u);
    if (short_write) {
        short_write = 0;
        length /= 2u;
    }
    memcpy(config, buf, length);
    return (int32_t)length;
}

static z63_status_t close_config(int32_t fd)
{
    assert(fd == 1 || fd == 2);
    return Z63_OK;
}

static z63_status_t register_item(const z63_menu_item_t *item)
{
    unsigned mode = strcmp(item->id, "grid.photo") != 0;
    assert(!strcmp(item->id, mode ? "grid.video" : "grid.photo"));
    assert(item->option_count == 9 && !strcmp(item->option_labels[8], "90%"));
    menus[mode] = *item;
    return Z63_OK;
}

static z63_status_t log_message(uint32_t severity, const char *tag, const char *message)
{
    assert(severity == 3 && !strcmp(tag, "grid_unlock") && *message);
    ++failures;
    return Z63_OK;
}

int main(void)
{
    const z63_api_t api = {
        .abi_version = ZMOD_ABI_VERSION_1, .struct_size = sizeof(api),
        .caps = Z63_GRID_CAPS, .ram_table_read = read_table, .ram_table_write = write_table,
        .file_open = open_config, .file_read = read_config, .file_write = write_config,
        .file_close = close_config, .menu_register_item = register_item, .log_write = log_message,
        .grid_ui_register = native_register
    };
    assert(z63_grid_crc(0) == 0x2144df1cu);
    for (unsigned i = 0; i < 10; ++i) {
        assert(z63_grid_is_stock(0, i) == (i == 0 || i == 1 || i == 4 || i == 6 || i == 7));
        assert(z63_grid_is_stock(1, i) == (i == 0 || i == 1 || i == 2 || i == 3 ||
                                            i == 5 || i == 6 || i == 8));
    }
    table.crc32 = z63_grid_crc(0);
    assert(z63_grid_entry(&api, NULL) == Z63_OK);
    menus[0].on_change(2, menus[0].user_ctx);
    menus[1].on_change(4, menus[1].user_ctx);
    assert(z63_grid_valid(&table) && table.selections == 0x402);
    assert(native_calls==1&&native_selected(0)==2&&native_selected(1)==4);
    assert(!strcmp(config, "photo=2\nvideo=4\n"));

    reject_cas = 1;
    menus[0].on_change(3, menus[0].user_ctx);
    reject_cas = 0;
    short_write = 1;
    menus[1].on_change(7, menus[1].user_ctx);
    menus[1].on_change(9, menus[1].user_ctx);
    assert(failures == 2 && z63_grid_valid(&table) && table.selections == 0x402);
    assert(!strcmp(config, "photo=2\nvideo=4\n"));
    assert(menus[0].current_value == 2 && menus[1].current_value == 4);

    table = (z63_grid_record_t){0, z63_grid_crc(0)};
    assert(z63_grid_entry(&api, NULL) == Z63_OK && table.selections == 0x402);
    menus[0].on_change(7, menus[0].user_ctx);
    assert(z63_grid_is_stock(0, menus[0].current_value));
    assert(z63_grid_valid(&table) && table.selections == 0x407);
    config[6] = '9';
    assert(z63_grid_entry(&api, NULL) == Z63_ERR_INVALID && table.selections == 0x407);
    table.crc32 ^= 1;
    assert(z63_grid_entry(&api, NULL) == Z63_ERR_MISMATCH);
    assert(native_calls==2&&native_selected(0)==UINT32_MAX);
    puts("grid_unlock host tests passed");
    return 0;
}
