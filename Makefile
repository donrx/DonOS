ASM=nasm

SRC_DIR=src
BUILD_DIR=build
ASSET_DIR=assets

.PHONY: all clean run zip

all: floppy_image

#
# Floppy image
#
floppy_image: $(BUILD_DIR)/main_floppy.img

$(BUILD_DIR)/bootloader.bin: $(SRC_DIR)/bootloader/boot.asm | $(BUILD_DIR)
	$(ASM) $< -f bin -o $@

# New intermediate target for the BPB-patched bootloader
$(BUILD_DIR)/bootloader_patched.bin: $(BUILD_DIR)/bootloader.bin $(BUILD_DIR)/main_floppy.img_fat
	cp $(BUILD_DIR)/bootloader.bin $@
	dd if=$(BUILD_DIR)/main_floppy.img_fat of=$@ bs=1 skip=3 seek=3 count=59 conv=notrunc

# Separate the bare FAT image from the final one
$(BUILD_DIR)/main_floppy.img_fat: | $(BUILD_DIR)
	dd if=/dev/zero of=$@ bs=512 count=2880
	mkfs.fat -F 12 -R 18 -n "NBOS" $@

$(BUILD_DIR)/main_floppy.img: $(BUILD_DIR)/bootloader_patched.bin $(BUILD_DIR)/stage2.bin $(BUILD_DIR)/kernel.bin
	cp $(BUILD_DIR)/main_floppy.img_fat $@
	dd if=$(BUILD_DIR)/bootloader_patched.bin of=$@ conv=notrunc
	dd if=$(BUILD_DIR)/stage2.bin of=$@ bs=512 seek=1 conv=notrunc
	mcopy -i $@ $(BUILD_DIR)/kernel.bin "::kernel.bin"
	mcopy -i $@ $(ASSET_DIR)/hello.txt "::hello.txt"
	mcopy -i $@ $(ASSET_DIR)/VGA8.F16 "::VGA8.F16"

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
C_SOURCES := $(sort $(shell find $(SRC_DIR)/kernel -name '*.c'))
C_OBJECTS  := $(patsubst $(SRC_DIR)/kernel/%.c, $(BUILD_DIR)/%.o, $(C_SOURCES))
-include $(C_OBJECTS:.o=.d)

$(BUILD_DIR)/%.o: $(SRC_DIR)/kernel/%.c | $(BUILD_DIR)
	mkdir -p $(dir $@)
	gcc -m32 -ffreestanding -fno-stack-protector -nostdlib -fno-pic \
		-mno-sse -mno-sse2 -mno-mmx \
		-g \
		-MMD -MP \
		-I$(SRC_DIR)/kernel -c $< -o $@

$(BUILD_DIR)/isr_asm.o: $(SRC_DIR)/kernel/cpu/isr.asm | $(BUILD_DIR)
	nasm -f elf32 $< -o $@

$(BUILD_DIR)/switch.o: $(SRC_DIR)/kernel/switch.asm | $(BUILD_DIR)
	nasm -f elf32 $< -o $@

$(BUILD_DIR)/kernel.elf: $(SRC_DIR)/kernel/main.asm $(C_OBJECTS) $(BUILD_DIR)/isr_asm.o $(BUILD_DIR)/switch.o | $(BUILD_DIR)
	nasm -f elf32 $(SRC_DIR)/kernel/main.asm -o $(BUILD_DIR)/main.o
	ld -m elf_i386 -T linker.ld $(BUILD_DIR)/main.o $(C_OBJECTS) $(BUILD_DIR)/isr_asm.o $(BUILD_DIR)/switch.o -o $(BUILD_DIR)/kernel.elf

$(BUILD_DIR)/kernel.bin: $(BUILD_DIR)/kernel.elf
	objcopy -O binary $(BUILD_DIR)/kernel.elf $(BUILD_DIR)/kernel.bin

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
run: floppy_image
	qemu-system-i386 -drive format=raw,file=$(BUILD_DIR)/main_floppy.img,if=floppy -no-reboot -d int,cpu_reset 2>&1 | tail -50

#
# Zip
#
zip:
	make
	zip -r ~/os-dev.zip . -x "weekly-release/*"