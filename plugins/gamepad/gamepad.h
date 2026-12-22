#ifndef Z63_GAMEPAD_H
#define Z63_GAMEPAD_H

#include "zmod_abi.h"

#define Z63_GAMEPAD_CONFIG_PATH "NikonRuntime/data/gamepad/config.ini"
#define Z63_GAMEPAD_REQUIRED_CAPS \
    (ZMOD_CAP_LOG | ZMOD_CAP_CARD_FS | ZMOD_CAP_UI_MENU | ZMOD_CAP_BLE)

int z63_gamepad_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx);

#endif
