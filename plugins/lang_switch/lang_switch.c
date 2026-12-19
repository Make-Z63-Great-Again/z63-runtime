/* RAM-only locale switch. The resident host owns image/callback lifetime and dispatches
 * Z63_MOD_FLAG_UNLOAD before releasing it. No firmware addresses or persistent writes. */
#include "lang_switch.h"

typedef struct lang_state {
    z63_api_t api;
    uint32_t original[2];
    uint32_t current[2];
    uint32_t selected;
    int saved;
    int initialized;
    z63_status_t status;
} lang_state_t;
static lang_state_t state;
static const char *const labels[] = {
    "Auto: 简体中文", "简体中文 (zh-CN)", "繁體中文 (zh-TW)",
    "English", "日本語", "Restore Original"
};
static const uint32_t pairs[5][2] = {
    {0x1au, 8u}, {0x1au, 8u}, {0x1bu, 9u}, {0x04u, 1u}, {0x1du, 0u}
};

static z63_status_t snapshot(lang_state_t *s, uint32_t out[2])
{
    z63_status_t st = s->api.ram_table_read(Z63_TABLE_LANGUAGE_PROP, 0u, &out[0], 4u);
    if (st != Z63_OK) return st;
    return s->api.ram_table_read(Z63_TABLE_LANGUAGE_LOCALE, 0u, &out[1], 4u);
}

static z63_status_t apply(lang_state_t *s, uint32_t choice)
{
    uint32_t next[2];
    uint32_t before[2];
    z63_status_t st;
    if (choice > 5u) return Z63_ERR_INVALID;
    if (choice == 5u && !s->saved) return Z63_OK;
    st = snapshot(s, before);
    if (st != Z63_OK) return st;
    if (s->saved && (before[0] != s->current[0] || before[1] != s->current[1]))
        return Z63_ERR_MISMATCH;
    next[0] = choice == 5u ? s->original[0] : pairs[choice][0];
    next[1] = choice == 5u ? s->original[1] : pairs[choice][1];
    st = s->api.ram_table_write(Z63_TABLE_LANGUAGE_PROP, 0u, &before[0], &next[0], 4u);
    if (st != Z63_OK) return st;
    st = s->api.ram_table_write(Z63_TABLE_LANGUAGE_LOCALE, 0u, &before[1], &next[1], 4u);
    if (st != Z63_OK) {
        z63_status_t rb = s->api.ram_table_write(Z63_TABLE_LANGUAGE_PROP, 0u,
                                                &next[0], &before[0], 4u);
        return rb == Z63_OK ? st : Z63_ERR_IO;
    }
    if (!s->saved) {
        s->original[0] = before[0]; s->original[1] = before[1]; s->saved = 1;
    }
    s->current[0] = next[0]; s->current[1] = next[1]; s->selected = choice;
    return Z63_OK;
}

static void on_change(uint32_t value, void *ctx)
{
    lang_state_t *s = (lang_state_t *)ctx;
    if (s != NULL) s->status = apply(s, value);
}

int z63_lang_switch_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    z63_menu_item_t item;
    z63_input_event_t ev;
    z63_status_t st;
    if (ctx != NULL && (ctx->flags & Z63_MOD_FLAG_UNLOAD) != 0u) {
        if (!state.initialized) return Z63_OK;
        st = apply(&state, 5u);
        /* Callback removal is the resident host's responsibility before freeing image. */
        if (st == Z63_OK) state.initialized = 0;
        return st;
    }
    if (api == NULL || api->abi_version < ZMOD_ABI_VERSION_1 ||
        api->struct_size < offsetof(z63_api_t, ram_table_read) + sizeof(api->ram_table_read))
        return Z63_ERR_UNSUPPORTED;
    if ((api->caps & Z63_LANG_REQUIRED_CAPS) != Z63_LANG_REQUIRED_CAPS ||
        api->ram_table_read == NULL || api->ram_table_write == NULL ||
        api->menu_register_item == NULL || api->menu_poll_event == NULL) return Z63_ERR_DENIED;
    if (!state.initialized) {
        /* Copy the advertised ABI prefix so future optional tails do not make
         * this older extension over-read a shorter ABI-v1 host table. */
        { size_t n = api->struct_size < sizeof(state.api) ? api->struct_size : sizeof(state.api);
          uint8_t *d = (uint8_t *)&state.api; const uint8_t *src = (const uint8_t *)api;
          for (size_t i = 0; i < sizeof(state.api); ++i) d[i] = i < n ? src[i] : 0; }
        state.saved = 0;
        state.selected = 0u;
        state.status = Z63_OK;
        st = apply(&state, 0u);
        if (st != Z63_OK) return st;
        state.initialized = 1;
    }
    item.id = "lang_switch.language"; item.label = "语言切换";
    item.option_count = 6u; item.current_value = state.selected; item.option_labels = labels;
    item.on_change = on_change; item.user_ctx = &state;
    st = api->menu_register_item(&item);
    if (st != Z63_OK) {
        z63_status_t restore = apply(&state, 5u);
        if (restore == Z63_OK) state.initialized = 0;
        return restore == Z63_OK ? st : restore;
    }
    while (api->menu_poll_event(&ev) == Z63_OK) {
        if (!ev.pressed) continue;
        if (ev.key == Z63_KEY_BACK) break;
        if (ev.key == Z63_KEY_UP || ev.key == Z63_KEY_RIGHT || ev.key == Z63_KEY_OK)
            on_change((state.selected + 1u) % 6u, &state);
        else if (ev.key == Z63_KEY_DOWN || ev.key == Z63_KEY_LEFT)
            on_change((state.selected + 5u) % 6u, &state);
        if (state.status != Z63_OK) return state.status;
    }
    return Z63_OK;
}

#if defined(__APPLE__) && (defined(__GNUC__) || defined(__clang__))
__attribute__((weak))
#endif
int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    return z63_lang_switch_entry(api, ctx);
}
