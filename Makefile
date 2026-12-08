CC = gcc
AS = as
LD = ld

CFLAGS = -m32 -ffreestanding -O2 -Wall -Wextra -fno-exceptions -fno-stack-protector
ASFLAGS = --32
LDFLAGS = -m elf_i386 -T linker.ld

all: myos.iso

boot.o: boot.s
	$(AS) $(ASFLAGS) boot.s -o boot.o

kernel.o: kernel.c
	$(CC) $(CFLAGS) -c kernel.c -o kernel.o

myos.bin: boot.o kernel.o linker.ld
	$(LD) $(LDFLAGS) boot.o kernel.o -o myos.bin

myos.iso: myos.bin iso/boot/grub/grub.cfg
	cp myos.bin iso/boot/myos.bin
	grub-mkrescue -o myos.iso iso

run: myos.iso
	qemu-system-i386 -cdrom myos.iso

clean:
	rm -f *.o *.bin *.iso iso/boot/myos.bin
