ASM=nasm
CC=gcc
LD=ld

SRC_DIR=src
BUILD_DIR=build
ASSET_DIR=assets

CFLAGS = -m32 -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
         -mno-sse -mno-sse2 -mno-mmx -nostdlib -std=gnu11 -Wall -Wextra \
         -I$(SRC_DIR)/kernel -MMD -MP -g
KERNEL_C_SRCS := $(shell find $(SRC_DIR)/kernel -name '*.c')
KERNEL_ASM_SRCS := $(shell find $(SRC_DIR)/kernel -name '*.asm')

KERNEL_OBJS := $(patsubst $(SRC_DIR)/%.c, $(BUILD_DIR)/%.o, $(KERNEL_C_SRCS))
KERNEL_OBJS += $(patsubst $(SRC_DIR)/%.asm, $(BUILD_DIR)/%.asm.o, $(KERNEL_ASM_SRCS))

OBJS_WITHOUT_MAIN := $(filter-out $(BUILD_DIR)/kernel/main.asm.o, $(KERNEL_OBJS))

.PHONY: all clean run zip debug

all: floppy_image $(BUILD_DIR)/kernel.elf

#
# Floppy image
#
floppy_image: $(BUILD_DIR)/main_floppy.img

$(BUILD_DIR)/main_floppy.img: $(BUILD_DIR)/bootloader.bin $(BUILD_DIR)/stage2.bin $(BUILD_DIR)/kernel.bin
	dd if=/dev/zero of=$@ bs=512 count=2880
	mformat -i $@ -f 1440 -R 2 ::
	dd if=$(BUILD_DIR)/bootloader.bin of=$@ bs=1 count=3 conv=notrunc
	dd if=$(BUILD_DIR)/bootloader.bin of=$@ bs=1 skip=62 seek=62 conv=notrunc
	dd if=$(BUILD_DIR)/stage2.bin of=$@ bs=512 seek=1 conv=notrunc
	mcopy -i $@ $(BUILD_DIR)/kernel.bin "::kernel.bin"
	mcopy -i $@ $(ASSET_DIR)/hello.txt "::hello.txt"
	mcopy -i $@ $(ASSET_DIR)/VGA8.F16 "::VGA8.F16"
	mmd -i $@ "::$(SRC_DIR)"
	mcopy -s -i $@ $(SRC_DIR)/* "::$(SRC_DIR)/"

#
# Bootloader
#
$(BUILD_DIR)/bootloader.bin: $(SRC_DIR)/bootloader/boot.asm | $(BUILD_DIR)
	$(ASM) $< -f bin -o $@

#
# Stage 2 bootloader
#
$(BUILD_DIR)/stage2.bin: $(SRC_DIR)/bootloader/stage2.asm | $(BUILD_DIR)
	$(ASM) $< -f bin -o $@

#
# Kernel
#
$(BUILD_DIR)/kernel.bin: $(BUILD_DIR)/kernel/main.asm.o $(OBJS_WITHOUT_MAIN) linker.ld
	$(LD) -m elf_i386 -T linker.ld -o $@ $(BUILD_DIR)/kernel/main.asm.o $(OBJS_WITHOUT_MAIN)

$(BUILD_DIR)/kernel/%.o: $(SRC_DIR)/kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel/%.asm.o: $(SRC_DIR)/kernel/%.asm
	@mkdir -p $(dir $@)
	$(ASM) $< -f elf32 -g -F dwarf -o $@

$(BUILD_DIR)/kernel.elf: $(BUILD_DIR)/kernel/main.asm.o $(OBJS_WITHOUT_MAIN) linker_elf.ld
	$(LD) -m elf_i386 -T linker_elf.ld -o $@ $(BUILD_DIR)/kernel/main.asm.o $(OBJS_WITHOUT_MAIN)

#
# Build Directory
#
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

#
# Clean
#
clean:
	rm -rf $(BUILD_DIR)
	rm ~/os-dev.zip

#
# Run
#
debug: floppy_image $(BUILD_DIR)/kernel.elf
	qemu-system-i386 \
      -drive format=raw,file=$(BUILD_DIR)/main_floppy.img,if=floppy \
      -s -S -no-reboot -no-shutdown \
      -d int,cpu_reset -D qemu.log &
  
run: floppy_image
	qemu-system-i386 -drive format=raw,file=$(BUILD_DIR)/main_floppy.img,if=floppy

#
# Zip
#
zip:
	make
	zip -r ~/os-dev.zip . -x "weekly-release/*"

-include $(shell find $(BUILD_DIR) -name '*.d' 2>/dev/null)