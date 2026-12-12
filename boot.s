.set ALIGN,    1<<0
.set MEMINFO,  1<<1
.set VIDINFO,  1<<2             # Request VESA graphics mode from GRUB
.set FLAGS,    ALIGN | MEMINFO | VIDINFO
.set MAGIC,    0x1BADB002
.set CHECKSUM, -(MAGIC + FLAGS)

.section .multiboot
.align 4
.long MAGIC
.long FLAGS
.long CHECKSUM

# Header address fields (unused because bit 16 of FLAGS is 0)
.long 0, 0, 0, 0, 0

# Video mode request fields
.long 0                         # 0 = Linear graphics mode
.long 1024                      # Width (pixels)
.long 768                       # Height (pixels)
.long 32                        # Depth (32 bits per pixel)

.section .bss
.align 16
stack_bottom:
.skip 16384
stack_top:

.section .text
.global _start
.type _start, @function
_start:
    mov $stack_top, %esp

    push %ebx                   # 2nd parameter: multiboot_info_t* mbi
    push %eax                   # 1st parameter: uint32_t magic
    call kernel_main

    cli
1:  hlt
    jmp 1b
