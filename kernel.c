#include <stdint.h>

#define VGA_MEMORY ((uint16_t*)0xB8000)
#define VGA_WIDTH  80
#define VGA_HEIGHT 25
#define DELAY_COUNT 100000000

static uint8_t row = 0;

void clear_screen(void) {
    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) {
        VGA_MEMORY[i] = (uint16_t)' ' | (0x07 << 8);
    }
    row = 0;
}

void print_line(const char* str) {
    if (row >= VGA_HEIGHT) {
        clear_screen();
    }
    for (uint8_t col = 0; str[col] != '\0' && col < VGA_WIDTH; col++) {
        VGA_MEMORY[row * VGA_WIDTH + col] = (uint16_t)str[col] | (0x0A << 8); // Light green on black
    }
    row++;
}

void delay(void) {
    for (volatile uint32_t i = 0; i < DELAY_COUNT; i++) {
        __asm__ volatile ("nop");
    }
}

void kernel_main(void) {
    clear_screen();
    while (1) {
        print_line("Hello, World!");
        delay();
    }
}
