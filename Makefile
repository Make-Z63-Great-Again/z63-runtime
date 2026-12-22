CC ?= cc
CFLAGS_CORE := -std=c11 -Wall -Wextra -Werror -Wpedantic -Iinclude
BUILD := build
RUNTIME_CORE := $(filter-out runtime/entry.c,$(wildcard runtime/*.c))
export PYTHONDONTWRITEBYTECODE := 1
export Z63_TEST_BUILD := $(abspath $(BUILD))
CLANG_AARCH64 ?= clang
LD_LLD ?= ld.lld
PROFILE := configs/z6iii_c201.toml
TARGET_PROFILE := $(PROFILE)
CARD_BUILD := $(BUILD)/obj
CARD_DIR := $(BUILD)/dist
CARD_PORT_SOURCE := z6iii_c201
CARD_PORT_VERSION := c201
CARD_PORT := $(CARD_DIR)/ports/z6iii-c201.port
BOOT := $(CARD_DIR)/FENESTRA/BOOT.BIN
MODULES ?= video_orient shutter_sound grid_unlock lang_switch qr_scan gamepad
.DELETE_ON_ERROR:
.PHONY: all boot port plugins card test clean
all: boot port plugins card
boot: $(BOOT)
port: $(CARD_PORT)
plugins: plugin-set
card: boot port $(addsuffix .zmod,$(addprefix $(CARD_DIR)/modules/,$(MODULES)))
	python3 tools/card.py $(BUILD) $(MODULES)

CARD_HEADERS := $(wildcard include/*.h runtime/*.h)
CARD_TOOLS := runtime/z63rt_image.py plugins/tools/elf_to_zmod.py plugins/tools/zmod_pack.py
C200_NOR_QEMU_TEST ?= 0
C200_NAND_QEMU_TEST ?= 0
C200_WIFI_QEMU_TEST ?= 0
Z63_LIVE_PHOTO_QEMU ?= 0
Z63_HSFC_RAW_QEMU ?= 0
Z63_OPEN_GATE_QEMU ?= 0
CARD_FLAGS := -DZ63_OPEN_GATE_QEMU=$(Z63_OPEN_GATE_QEMU) -DZ63_HSFC_RAW_QEMU=$(Z63_HSFC_RAW_QEMU) -DZ63_LIVE_PHOTO_QEMU=$(Z63_LIVE_PHOTO_QEMU) -DC200_WIFI_QEMU_TEST=$(C200_WIFI_QEMU_TEST) -DC200_NAND_QEMU_TEST=$(C200_NAND_QEMU_TEST) -DC200_NOR_QEMU_TEST=$(C200_NOR_QEMU_TEST) --target=aarch64-none-elf $(CFLAGS_CORE) -Iruntime -Iconfigs -MMD -MP -Os -fPIE -ffreestanding -fno-common -ffunction-sections -fdata-sections
CARD_LINK := --no-undefined --gc-sections -z max-page-size=4096

$(CARD_BUILD)/%.o: %.c $(CARD_HEADERS)
	@mkdir -p $(@D)
	"$(CLANG_AARCH64)" $(CARD_FLAGS) -c $< -o $@

ifeq ($(CARD_PORT_SOURCE),z6iii_c201)
C201_WRITER := $(CARD_BUILD)/ports/z6iii_c201
$(C201_WRITER)/card_entry.o: ports/z6iii_c201/card_services.h
$(C201_WRITER)/writer_entry.o: ports/z6iii_c201/writer_entry.S
	@mkdir -p $(@D)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf -c $< -o $@
$(C201_WRITER)/writer_dispatch.o: CARD_FLAGS += -mgeneral-regs-only
$(C201_WRITER)/writer_dispatch.o: ports/z6iii_c201/writer_bridge.h
CARD_WRITER_OBJS := $(C201_WRITER)/writer_entry.o $(C201_WRITER)/writer_dispatch.o
endif

$(CARD_BUILD)/port.elf: $(addprefix $(CARD_BUILD)/,ports/$(CARD_PORT_SOURCE)/card_entry.o ports/$(CARD_PORT_SOURCE)/card_services.o ports/$(CARD_PORT_SOURCE)/card_video.o ports/$(CARD_PORT_SOURCE)/$(CARD_PORT_SOURCE)_port.o runtime/z63_mem.o) $(CARD_WRITER_OBJS) boot/image.ld configs/target_profile.h
	"$(LD_LLD)" $(CARD_LINK) -T boot/image.ld -e z63rt_$(CARD_PORT_VERSION)_prepare $(filter %.o,$^) -o $@

$(CARD_PORT): $(CARD_BUILD)/port.elf $(TARGET_PROFILE) $(CARD_TOOLS) configs/target_profile.h
	@mkdir -p $(@D)
	python3 runtime/z63rt_image.py build $< --kind port --profile $(TARGET_PROFILE) -o $@

	python3 runtime/z63rt_image.py validate $@ --kind port --profile $(PROFILE)

BOOT_OBJECTS := $(addprefix $(CARD_BUILD)/,boot/entry.o boot/container.o $(patsubst %.c,%.o,$(wildcard runtime/*.c)))
$(CARD_BUILD)/boot/entry.o: CARD_FLAGS += -mgeneral-regs-only
$(CARD_BUILD)/boot.elf: $(BOOT_OBJECTS) boot/image.ld
	"$(LD_LLD)" $(CARD_LINK) -T boot/image.ld -e entry $(BOOT_OBJECTS) -o $@

$(BOOT): $(CARD_BUILD)/boot.elf tools/pack_boot.py $(CARD_TOOLS)
	@mkdir -p $(@D)
	python3 tools/pack_boot.py $< $@

-include $(wildcard $(CARD_BUILD)/boot/*.d $(CARD_BUILD)/runtime/*.d $(CARD_BUILD)/ports/z6iii_c201/*.d)
$(CARD_BUILD)/ports/$(CARD_PORT_SOURCE)/card_video.o: ports/$(CARD_PORT_SOURCE)/card_video.S
	@mkdir -p $(@D)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf -I$(CARD_BUILD) -c $< -o $@

include plugins/build.mk
include tests/build.mk

clean:
	rm -rf build
