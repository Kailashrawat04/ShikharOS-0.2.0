# GNU Make. No network, root privileges or loop mounts are needed.
.DEFAULT_GOAL := iso
ARCHES := x86-64 aarch64 riscv64
KCC ?= clang
KLD ?= ld.lld
HOSTCC ?= cc
BUILD := build
IMAGE := $(BUILD)/ShikharOS.iso
LIM := third_party/limine
COMMON := $(wildcard kernel/*/*.c)
BASEFLAGS := -std=c17 -O2 -g -fdebug-compilation-dir=. -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-stack-check -fno-lto -fno-pic -fno-pie -fno-unwind-tables \
  -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections \
  -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -Ikernel/include -I$(LIM)
TARGET_x86-64 := --target=x86_64-unknown-none-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only
TARGET_aarch64 := --target=aarch64-unknown-none-elf -mgeneral-regs-only
TARGET_riscv64 := --target=riscv64-unknown-elf -march=rv64imac_zicsr -mabi=lp64 -mcmodel=medany -mno-relax -msmall-data-limit=0
.PHONY: iso clean verify run test check matrix
verify:
	python3 scripts/check_vendor.py

define build_arch
SOURCES_$(1) := $(COMMON) $(wildcard kernel/arch/$(1)/*.c kernel/arch/$(1)/*.S)
OBJECTS_$(1) := $$(addprefix $(BUILD)/$(1)/,$$(addsuffix .o,$$(SOURCES_$(1))))
$(BUILD)/$(1)/%.o: % Makefile
	@mkdir -p $$(@D)
	@$$(KCC) $(BASEFLAGS) $(TARGET_$(1)) -MMD -MP -DBUILD_DIR="$(BUILD)" -DARCH_NAME='"$(1)"' $$(EXTRA_CFLAGS) -c $$< -o $$@
$(BUILD)/$(1).elf: $$(OBJECTS_$(1)) boot/kernel.ld
	@$$(KLD) -nostdlib -static --gc-sections -z max-page-size=4096 -T boot/kernel.ld $$(OBJECTS_$(1)) -o $$@
	@echo "Linked $$@"
-include $$(OBJECTS_$(1):.o=.d)
endef
$(foreach arch,$(ARCHES),$(eval $(call build_arch,$(arch))))
$(BUILD)/limine: $(LIM)/limine.c $(LIM)/limine-bios-hdd.h | verify
	@mkdir -p $(BUILD)
	$(HOSTCC) -std=c99 -D_FILE_OFFSET_BITS=64 -O2 $< -o $@
iso: $(IMAGE)
$(IMAGE): $(foreach arch,$(ARCHES),$(BUILD)/$(arch).elf) $(BUILD)/limine boot/limine.conf scripts/iso.sh $(wildcard $(LIM)/*) third_party/FONT-LICENSE | verify
	sh scripts/iso.sh "$(BUILD)"
run: iso
	python3 scripts/vm.py --iso $(IMAGE)
check: verify
	python3 tests/host.py
test: iso check
	python3 tests/boot.py --iso $(IMAGE) bios
matrix: iso check
	python3 tests/boot.py --iso $(IMAGE) bios uefi arm64 riscv64
clean:
	rm -rf build

# Trusted ring 3 demonstrations are linked separately from the kernel.
APPFILES := $(addprefix $(BUILD)/user/,hello.elf counter.elf fault-demo.elf compute.elf)
$(BUILD)/user/%.elf: user/%.c user/api.h user/link.ld Makefile
	@mkdir -p $(@D)
	@$(KCC) $(BASEFLAGS) --target=x86_64-unknown-none-elf -mgeneral-regs-only -mno-red-zone -c $< -o $@.o
	@$(KLD) -nostdlib -static -s -T user/link.ld -z max-page-size=4096 $@.o -o $@
$(BUILD)/x86-64/kernel/arch/x86-64/user.S.o: $(APPFILES)

.PHONY: negative keyboard
negative:
	python3 tests/failures.py
keyboard: iso
	python3 tests/keyboard.py

.PHONY: storage
storage: iso
	python3 tests/storage.py
