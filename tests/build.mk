$(BUILD)/test_runtime_core: tests/test_runtime_core.c $(RUNTIME_CORE) runtime/*.h tests/zmod_fixture.c include/zmod_abi.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_CORE) -Iruntime -g $(SAN_FLAGS) -o $@ tests/test_runtime_core.c $(RUNTIME_CORE) tests/zmod_fixture.c

$(BUILD)/test_orchestrator: tests/test_orchestrator.c $(RUNTIME_CORE) runtime/*.h tests/zmod_fixture.c include/zmod_abi.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_CORE) -Iruntime -g $(SAN_FLAGS) -o $@ tests/test_orchestrator.c $(RUNTIME_CORE) tests/zmod_fixture.c



c-test: $(BUILD)/test_runtime_core
	@rm -rf $(BUILD)/fixtures
	python3 tests/gen_zmod_fixtures.py $(BUILD)/fixtures
	$(BUILD)/test_runtime_core $(BUILD)/fixtures

$(BUILD)/host/hello.zmod: $(BUILD)/hello.elf $(CARD_TOOLS)
	@mkdir -p $(@D)
	python3 plugins/tools/elf_to_zmod.py $< -o $@ --target-fw-sha256 "$$(python3 -c 'print("11"*32)')" --kind app --caps 0x1 >/dev/null

$(BUILD)/hello.elf: tests/zmod_fixture.c plugins/module.ld
	@mkdir -p $(BUILD)
	"$(CLANG_AARCH64)" --target=aarch64-none-elf $(CFLAGS_CORE) -O2 -fPIE -ffreestanding -fno-common -c tests/zmod_fixture.c -o $(BUILD)/hello.o
	"$(LD_LLD)" -pie -z max-page-size=4096 --no-undefined -T plugins/module.ld $(BUILD)/hello.o -o $@

orch-test: $(BUILD)/test_orchestrator $(BUILD)/host/hello.zmod
	Z63_TEST_BUILD=$(abspath $(BUILD))/host $(BUILD)/test_orchestrator

$(BUILD)/test_grid_unlock_host: tests/test_grid_unlock_host.c plugins/grid_unlock/grid_unlock.c plugins/grid_unlock/grid_unlock.h include/zmod_abi.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_CORE) -DZ63_GRID_HOST_TEST -Iplugins/grid_unlock -g $(SAN_FLAGS) -o $@ tests/test_grid_unlock_host.c plugins/grid_unlock/grid_unlock.c

.PHONY: grid-test
grid-test: $(BUILD)/test_grid_unlock_host
	$(BUILD)/test_grid_unlock_host

$(BUILD)/test_lang_switch_host: tests/test_lang_switch_host.c plugins/lang_switch/lang_switch.c plugins/lang_switch/lang_switch.h runtime/runtime.c include/zmod_abi.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_CORE) -Iruntime -g $(SAN_FLAGS) -o $@ tests/test_lang_switch_host.c plugins/lang_switch/lang_switch.c runtime/runtime.c

.PHONY: lang-test
lang-test: $(BUILD)/test_lang_switch_host
	$(BUILD)/test_lang_switch_host
$(BUILD)/test_qr_scan_host: tests/test_qr_scan_host.c $(QR_SOURCES) $(QR_HEADERS) include/zmod_abi.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS_CORE) -Iplugins/qr_scan -fno-math-errno -g $(SAN_FLAGS) tests/test_qr_scan_host.c $(QR_SOURCES) -o $@
.PHONY: qr-test
qr-test: $(BUILD)/test_qr_scan_host
	$(BUILD)/test_qr_scan_host

$(BUILD)/test_resume: tests/test_resume.c ports/z6iii_c201/resume.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS_CORE) -g $(SAN_FLAGS) $< -o $@
.PHONY: resume-test
resume-test: $(BUILD)/test_resume
	$<

test: all c-test orch-test lang-test grid-test qr-test resume-test
	python3 -m unittest discover -s tests

$(BUILD)/test_ultra: tests/test_ultra.c boot/ultra.h boot/routes.h configs/modules.def configs/target_profile.h include/z63rt_loader_abi.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS_CORE) -Iconfigs -Iboot $< -o $@

.PHONY: ultra-test
ultra-test: $(BUILD)/test_ultra
	$<

test: ultra-test
