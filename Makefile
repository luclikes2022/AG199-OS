#still ai need fix

CC = gcc
AS = as
LD = ld

CFLAGS = -m32 -ffreestanding -O2 -Wall -Wextra -fno-exceptions -fno-stack-protector
ASFLAGS = --32
LDFLAGS = -m elf_i386 -T linker.ld

BUILD_DIR = build
ISO_STAGE = $(BUILD_DIR)/iso
ISO_FILE = $(BUILD_DIR)/myos.iso

OBJS = $(BUILD_DIR)/boot.o $(BUILD_DIR)/kernel.o $(BUILD_DIR)/pci.o $(BUILD_DIR)/rtl8139.o $(BUILD_DIR)/net.o

QEMU_NET = -netdev user,id=net0 -device rtl8139,netdev=net0

.PHONY: all run run-only clean

all: $(ISO_FILE)

$(BUILD_DIR)/boot.o: boot.s
	mkdir -p $(BUILD_DIR)
	$(AS) $(ASFLAGS) boot.s -o $(BUILD_DIR)/boot.o

$(BUILD_DIR)/%.o: %.c
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/myos.bin: $(OBJS) linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $(BUILD_DIR)/myos.bin

$(ISO_FILE): $(BUILD_DIR)/myos.bin iso/boot/grub/grub.cfg
	mkdir -p $(ISO_STAGE)/boot/grub
	cp $(BUILD_DIR)/myos.bin $(ISO_STAGE)/boot/myos.bin
	cp iso/boot/grub/grub.cfg $(ISO_STAGE)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO_FILE) $(ISO_STAGE)
	rm -rf $(ISO_STAGE)

run: $(ISO_FILE)
	qemu-system-i386 -cdrom $(ISO_FILE) $(QEMU_NET)

run-only:
	qemu-system-i386 -cdrom $(ISO_FILE) $(QEMU_NET)

clean:
	rm -rf $(BUILD_DIR)
