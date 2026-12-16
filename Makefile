RPI_VERSION ?= 4
ARMGNU ?= aarch64-none-elf
BOOTMNT ?= /media/long/system-boot
PYTHON ?= python3
HOSTCC ?= gcc
TEST ?= 0
VARIANT := $(if $(filter 1,$(TEST)),test,release)
BUILD_DIR := build/$(VARIANT)
IMAGE := $(if $(filter 1,$(TEST)),kernel8-test.img,kernel8.img)
COPS := -DRPI_VERSION=$(RPI_VERSION) -Wall -Wextra -Werror -Wno-unused-parameter \
        -O2 -g -ffreestanding -fno-builtin -fno-stack-protector -fno-pie \
        -fno-asynchronous-unwind-tables -fno-unwind-tables -fstack-usage \
        -Iinclude -mgeneral-regs-only
ifeq ($(TEST),1)
COPS += -DRPIOS_TEST
endif
C_FILES := $(wildcard src/*.c)
ASM_FILES := $(wildcard src/*.S)
OBJ_FILES := $(patsubst src/%.c,$(BUILD_DIR)/%_c.o,$(C_FILES)) \
             $(patsubst src/%.S,$(BUILD_DIR)/%_s.o,$(ASM_FILES))
.DEFAULT_GOAL := all
.PHONY: all clean deploy armstub deploy-armstub host-test
all: $(IMAGE)
$(BUILD_DIR)/%_c.o: src/%.c Makefile
	mkdir -p "$(@D)"
	$(ARMGNU)-gcc $(COPS) -MMD -MP -c $< -o $@
$(BUILD_DIR)/%_s.o: src/%.S Makefile
	mkdir -p "$(@D)"
	$(ARMGNU)-gcc $(COPS) -MMD -MP -c $< -o $@
-include $(OBJ_FILES:.o=.d)
$(IMAGE): src/linker.ld $(OBJ_FILES)
	$(ARMGNU)-ld -T src/linker.ld -Map=$(BUILD_DIR)/kernel8.map -o $(BUILD_DIR)/kernel8.elf $(OBJ_FILES)
	$(ARMGNU)-objcopy -O binary $(BUILD_DIR)/kernel8.elf $@
# Deployment is always explicit and checks the requested destination first.
deploy: $(IMAGE)
	test -d "$(BOOTMNT)"
ifeq ($(RPI_VERSION),4)
	cp "$(IMAGE)" "$(BOOTMNT)/kernel8-rpi4.img"
else
	cp "$(IMAGE)" "$(BOOTMNT)/kernel8.img"
endif
	cp config.txt "$(BOOTMNT)/config.txt"
	sync
armstub/build/armstub_s.o: armstub/src/armstub.S
	mkdir -p "$(@D)"
	$(ARMGNU)-gcc $(COPS) -MMD -MP -c $< -o $@
armstub: armstub/build/armstub_s.o
	$(ARMGNU)-ld --section-start=.text=0 -o armstub/build/armstub.elf $<
	$(ARMGNU)-objcopy -O binary armstub/build/armstub.elf armstub-new.bin
deploy-armstub: armstub
	test -d "$(BOOTMNT)"
	cp armstub-new.bin "$(BOOTMNT)/armstub-new.bin"
	sync
host-test:
	$(PYTHON) scripts/test_host.py --cc "$(HOSTCC)"
clean:
	rm -rf build kernel8.img kernel8-test.img
