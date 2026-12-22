PROFILE_EG_SHA = $$(python3 -c 'import sys,tomllib; print(tomllib.load(open(sys.argv[1],"rb"))["target"]["eg_sha256"])' $(TARGET_PROFILE))
QR_SOURCES := plugins/qr_scan/qr_scan.c plugins/qr_scan/quirc/identify.c plugins/qr_scan/quirc/decode.c plugins/qr_scan/quirc/version_db.c
QR_HEADERS := plugins/qr_scan/wifi_qr.inc plugins/common/wifi_session.h plugins/common/zmod_draw.h plugins/qr_scan/qr_scan.h $(wildcard plugins/qr_scan/quirc/*.h)
QR_OBJECTS = $(patsubst %.c,$(BUILD)/%.o,$(QR_SOURCES))
$(BUILD)/plugins/qr_scan/%.o: plugins/qr_scan/%.c $(QR_HEADERS) include/zmod_abi.h
	@mkdir -p $(@D)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf $(CFLAGS_CORE) -O2 -fPIE -ffreestanding -fno-common -fno-math-errno -c $< -o $@
$(BUILD)/video_orient.elf: plugins/video_orient/video_orient.c plugins/video_orient/video_orient.h plugins/module.ld include/zmod_abi.h
	@mkdir -p $(BUILD)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf $(CFLAGS_CORE) -Iplugins/video_orient -mgeneral-regs-only -O2 -fPIE -ffreestanding -fno-common -c plugins/video_orient/video_orient.c -o $(BUILD)/video_orient.o
	"$(LD_LLD)" -pie -z max-page-size=4096 --no-undefined -T plugins/module.ld $(BUILD)/video_orient.o -o $@
$(BUILD)/shutter_sound.elf: plugins/shutter_sound/shutter_sound.c plugins/shutter_sound/shutter_sound.h plugins/module.ld include/zmod_abi.h
	@mkdir -p $(BUILD)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf $(CFLAGS_CORE) -Iplugins/shutter_sound -O2 -fPIE -ffreestanding -fno-common -c plugins/shutter_sound/shutter_sound.c -o $(BUILD)/shutter_sound.o
	"$(LD_LLD)" -pie -z max-page-size=4096 --no-undefined -T plugins/module.ld $(BUILD)/shutter_sound.o -o $@
$(BUILD)/grid_unlock.elf: plugins/grid_unlock/grid_unlock.c plugins/grid_unlock/grid_unlock.h plugins/module.ld include/zmod_abi.h
	@mkdir -p $(BUILD)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf $(CFLAGS_CORE) -Iplugins/grid_unlock -O2 -fPIE -ffreestanding -fno-common -mno-outline-atomics -c plugins/grid_unlock/grid_unlock.c -o $(BUILD)/grid_unlock.o
	"$(LD_LLD)" -pie -z max-page-size=4096 --no-undefined -T plugins/module.ld $(BUILD)/grid_unlock.o -o $@
$(BUILD)/lang_switch.elf: plugins/lang_switch/lang_switch.c plugins/lang_switch/lang_switch.h plugins/module.ld include/zmod_abi.h
	@mkdir -p $(BUILD)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf $(CFLAGS_CORE) -O2 -fPIE -ffreestanding -fno-common -c plugins/lang_switch/lang_switch.c -o $(BUILD)/lang_switch.o
	"$(LD_LLD)" -pie -z max-page-size=4096 --no-undefined -T plugins/module.ld $(BUILD)/lang_switch.o -o $@
$(BUILD)/qr_scan.elf: $(QR_OBJECTS) plugins/module.ld
	"$(LD_LLD)" -pie -z max-page-size=4096 --no-undefined -T plugins/module.ld $(QR_OBJECTS) -o $@
$(BUILD)/gamepad.elf: plugins/gamepad/gamepad.c plugins/gamepad/gamepad.h plugins/module.ld include/zmod_abi.h
	@mkdir -p $(BUILD)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf $(CFLAGS_CORE) -Iplugins/gamepad -O2 -fPIE -ffreestanding -fno-common -c plugins/gamepad/gamepad.c -o $(BUILD)/gamepad.o
	"$(LD_LLD)" -pie -z max-page-size=4096 --no-undefined -T plugins/module.ld $(BUILD)/gamepad.o -o $@
.PHONY: plugin-set
plugin-set: $(CARD_DIR)/modules/video_orient.zmod $(CARD_DIR)/modules/shutter_sound.zmod $(CARD_DIR)/modules/grid_unlock.zmod $(CARD_DIR)/modules/lang_switch.zmod $(CARD_DIR)/modules/qr_scan.zmod $(CARD_DIR)/modules/gamepad.zmod
$(CARD_DIR)/modules/video_orient.zmod: MOD_FLAGS := --kind ext --caps 0x15
$(CARD_DIR)/modules/shutter_sound.zmod: MOD_FLAGS := --kind ext --caps 0x55
$(CARD_DIR)/modules/grid_unlock.zmod: MOD_FLAGS := --kind ext --caps 0x55
$(CARD_DIR)/modules/lang_switch.zmod: MOD_FLAGS := --kind ext --caps 0x50
$(CARD_DIR)/modules/qr_scan.zmod: MOD_FLAGS := --kind ext --caps 0x72
$(CARD_DIR)/modules/gamepad.zmod: MOD_FLAGS := --kind ext --caps 0x215
$(CARD_DIR)/modules/%.zmod: $(BUILD)/%.elf $(TARGET_PROFILE) $(CARD_TOOLS)
	@mkdir -p $(@D)
	python3 plugins/tools/elf_to_zmod.py $< -o $@ --target-fw-sha256 "$(PROFILE_EG_SHA)" $(MOD_FLAGS) >/dev/null
	test "$$(wc -c < "$@")" -le 65536
