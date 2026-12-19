#ifndef Z63_LANG_SWITCH_H
#define Z63_LANG_SWITCH_H
#include "zmod_abi.h"
/* Logical table IDs; concrete RAM locations belong exclusively to the host profile. */
#define Z63_TABLE_LANGUAGE_PROP  16u
#define Z63_TABLE_LANGUAGE_LOCALE 17u
#define Z63_LANG_REQUIRED_CAPS (ZMOD_CAP_RAM_TABLE | ZMOD_CAP_UI_MENU)
int z63_lang_switch_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx);
#endif
