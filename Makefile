CC = gcc
AS = as
LD = ld

CFLAGS = -m32 -ffreestanding -O2 -Wall -Wextra -fno-exceptions -fno-stack-protector
ASFLAGS = --32
LDFLAGS = -m elf_i386 -T linker.ld

BUILD_DIR = build
ISO_STAGE = $(BUILD_DIR)/iso
ISO_FILE = $(BUILD_DIR)/myos.iso

.PHONY: all run run-only clean

all: $(ISO_FILE)

$(BUILD_DIR)/boot.o: boot.s
	mkdir -p $(BUILD_DIR)
	$(AS) $(ASFLAGS) boot.s -o $(BUILD_DIR)/boot.o

$(BUILD_DIR)/kernel.o: kernel.c
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c kernel.c -o $(BUILD_DIR)/kernel.o

$(BUILD_DIR)/myos.bin: $(BUILD_DIR)/boot.o $(BUILD_DIR)/kernel.o linker.ld
	$(LD) $(LDFLAGS) $(BUILD_DIR)/boot.o $(BUILD_DIR)/kernel.o -o $(BUILD_DIR)/myos.bin

$(ISO_FILE): $(BUILD_DIR)/myos.bin iso/boot/grub/grub.cfg
	mkdir -p $(ISO_STAGE)/boot/grub
	cp $(BUILD_DIR)/myos.bin $(ISO_STAGE)/boot/myos.bin
	cp iso/boot/grub/grub.cfg $(ISO_STAGE)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO_FILE) $(ISO_STAGE)
	rm -rf $(ISO_STAGE)

run: $(ISO_FILE)
	qemu-system-i386 -cdrom $(ISO_FILE)

run-only:
	qemu-system-i386 -cdrom $(ISO_FILE)

clean:
	rm -rf $(BUILD_DIR)
