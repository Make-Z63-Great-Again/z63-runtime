#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../plugins/lang_switch/lang_switch.h"
#include "runtime.h"
static uint32_t words[2] = {4u, 1u};
static z63_runtime_t runtime;
static z63_menu_item_t menu;
static int fail_locale;
static z63_status_t rd(uint32_t t, uint32_t o, void *b, size_t n)
{ return z63_runtime_ram_table_read(&runtime, t, o, b, n); }
static z63_status_t wr(uint32_t t, uint32_t o, const void *a, const void *b, size_t n)
{
    if (fail_locale && t == Z63_TABLE_LANGUAGE_LOCALE) return Z63_ERR_IO;
    return z63_runtime_ram_table_write(&runtime, t, o, a, b, n);
}
static z63_status_t reg(const z63_menu_item_t *m) { menu = *m; return Z63_OK; }
static z63_status_t poll(z63_input_event_t *e) { (void)e; return Z63_ERR_IO; }
int main(void)
{
    z63_host_ops_t ops = {0}; z63_api_t api; z63_mod_ctx_t ctx = {0};
    z63_ram_table_t tables[2] = {
        {Z63_TABLE_LANGUAGE_PROP, (uint8_t *)&words[0], 4u, Z63_RT_TABLE_WRITABLE},
        {Z63_TABLE_LANGUAGE_LOCALE, (uint8_t *)&words[1], 4u, Z63_RT_TABLE_WRITABLE}
    };
    uint32_t out;
    ops.ram_table_read = rd; ops.ram_table_write = wr;
    ops.menu_register_item = reg; ops.menu_poll_event = poll;
    z63_runtime_init(&runtime, NULL, Z63_LANG_REQUIRED_CAPS, &ops, tables, 2u);
    assert(rd(Z63_TABLE_LANGUAGE_PROP, 0u, &out, 4u) == Z63_ERR_DENIED);
    assert(z63_runtime_build_api(&runtime, Z63_LANG_REQUIRED_CAPS, &api) == Z63_OK);
    assert(rd(Z63_TABLE_LANGUAGE_PROP, 1u, &out, 4u) == Z63_ERR_INVALID);
    assert(rd(999u, 0u, &out, 4u) == Z63_ERR_DENIED);
    api.struct_size = (uint32_t)offsetof(z63_api_t, ram_table_read);
    assert(z63_lang_switch_entry(&api, &ctx) == Z63_ERR_UNSUPPORTED);
    api.struct_size = sizeof(api);
    fail_locale = 1;
    assert(z63_lang_switch_entry(&api, &ctx) == Z63_ERR_IO);
    assert(words[0] == 4u && words[1] == 1u);
    fail_locale = 0;
    assert(z63_lang_switch_entry(&api, &ctx) == Z63_OK);
    assert(words[0] == 26u && words[1] == 8u);
    assert(menu.option_count == 6u);
    assert(strcmp(menu.option_labels[5], "Restore Original") == 0);
    menu.on_change(2u, menu.user_ctx);
    assert(words[0] == 27u && words[1] == 9u);
    menu.on_change(4u, menu.user_ctx);
    assert(words[0] == 29u && words[1] == 0u);
    menu.on_change(5u, menu.user_ctx);
    assert(words[0] == 4u && words[1] == 1u);
    menu.on_change(0u, menu.user_ctx);
    words[1] = 99u;
    menu.on_change(3u, menu.user_ctx);
    assert(words[0] == 26u && words[1] == 99u);
    ctx.flags = Z63_MOD_FLAG_UNLOAD;
    assert(z63_lang_switch_entry(&api, &ctx) == Z63_ERR_MISMATCH);
    words[1] = 8u;
    assert(z63_lang_switch_entry(&api, &ctx) == Z63_OK);
    assert(words[0] == 4u && words[1] == 1u);
    assert(z63_lang_switch_entry(&api, &ctx) == Z63_OK);
    puts("lang_switch: snapshot, automatic apply, menu, rollback, conflict and unload passed");
    return 0;
}
