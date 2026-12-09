#include <stdint.h>
#include <stddef.h>

// VGA Text Mode constants
#define VGA_WIDTH  80
#define VGA_HEIGHT 25
volatile uint16_t* const VGA_MEMORY = (uint16_t*)0xB8000;

// Special key codes (above standard 0-127 ASCII)
#define KEY_LEFT  0x80
#define KEY_RIGHT 0x81

size_t cursor_row = 0;
size_t cursor_col = 0;
uint8_t terminal_color = 0x0F; // White text on black background

// --- Low-Level Port I/O ---
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

// --- VGA Screen Output ---
void disable_hardware_cursor(void) {
    outb(0x3D4, 0x0A);
    outb(0x3D5, 0x20); // Bit 5 disables the hardware underline cursor
}

void clear_screen(void) {
    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            VGA_MEMORY[y * VGA_WIDTH + x] = ((uint16_t)terminal_color << 8) | ' ';
        }
    }
    cursor_row = 0;
    cursor_col = 0;
}

void scroll_screen(void) {
    for (size_t y = 1; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            VGA_MEMORY[(y - 1) * VGA_WIDTH + x] = VGA_MEMORY[y * VGA_WIDTH + x];
        }
    }
    for (size_t x = 0; x < VGA_WIDTH; x++) {
        VGA_MEMORY[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = ((uint16_t)terminal_color << 8) | ' ';
    }
    cursor_row = VGA_HEIGHT - 1;
}

void putchar(char character) {
    if (character == '\n') {
        cursor_col = 0;
        cursor_row++;
    } else if (character == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
            VGA_MEMORY[cursor_row * VGA_WIDTH + cursor_col] = ((uint16_t)terminal_color << 8) | ' ';
        }
    } else {
        VGA_MEMORY[cursor_row * VGA_WIDTH + cursor_col] = ((uint16_t)terminal_color << 8) | character;
        cursor_col++;
        if (cursor_col >= VGA_WIDTH) {
            cursor_col = 0;
            cursor_row++;
        }
    }

    if (cursor_row >= VGA_HEIGHT) {
        scroll_screen();
    }
}

void print(const char* str) {
    for (size_t i = 0; str[i] != '\0'; i++) {
        putchar(str[i]);
    }
}

// --- PS/2 Keyboard Driver (Non-Blocking Polling Set 1) ---
const char scancode_lower[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' '
};

const char scancode_upper[128] = {
    0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0, ' '
};

int shift_pressed = 0;

// Returns 0 if no key is currently ready so the cursor can keep blinking
uint8_t keyboard_poll(void) {
    if (!(inb(0x64) & 1)) {
        return 0;
    }

    uint8_t scancode = inb(0x60);

    // Handle extended two-byte keys (Arrow keys start with 0xE0)
    if (scancode == 0xE0) {
        while (!(inb(0x64) & 1)) { } // Wait for the second byte
        uint8_t ext = inb(0x60);
        if (ext == 0x4B) return KEY_LEFT;
        if (ext == 0x4D) return KEY_RIGHT;
        return 0;
    }

    // Track Left Shift (0x2A) and Right Shift (0x36)
    if (scancode == 0x2A || scancode == 0x36) {
        shift_pressed = 1;
        return 0;
    }
    if (scancode == 0xAA || scancode == 0xB6) {
        shift_pressed = 0;
        return 0;
    }

    // Ignore key-release events
    if (scancode & 0x80) {
        return 0;
    }

    if (scancode < 128) {
        return (uint8_t)(shift_pressed ? scancode_upper[scancode] : scancode_lower[scancode]);
    }
    return 0;
}

// --- Software Blinking '|' Cursor & Line Redraw Helpers ---
void draw_cursor_char(char ch) {
    VGA_MEMORY[cursor_row * VGA_WIDTH + cursor_col] = ((uint16_t)terminal_color << 8) | (uint8_t)ch;
}

// Restores the real character under the cursor before moving or editing
void hide_cursor(const char* buffer, size_t cursor_index, size_t line_len) {
    char under = (cursor_index < line_len) ? buffer[cursor_index] : ' ';
    draw_cursor_char(under);
}

// Redraws the current input line from start_col onward
void redraw_line(size_t start_row, size_t start_col, const char* buffer, size_t line_len) {
    for (size_t i = 0; i <= line_len; i++) {
        size_t pos = start_row * VGA_WIDTH + start_col + i;
        char ch = (i < line_len) ? buffer[i] : ' ';
        VGA_MEMORY[pos] = ((uint16_t)terminal_color << 8) | (uint8_t)ch;
    }
}

// --- Kernel Entry Point ---
void kernel_main(void) {
    disable_hardware_cursor();
    clear_screen();
    print("AG199-OS: Keyboard test::\n");
    print("root> ");

    char line_buffer[70]; // Fits cleanly on one 80-col row after "root> "
    size_t line_len = 0;
    size_t cursor_index = 0;
    size_t prompt_start_col = cursor_col;

    uint32_t blink_counter = 0;
    int cursor_visible = 1;
    draw_cursor_char('|');

    while (1) {
        // 1. Handle cursor blink timing
        blink_counter++;
        if (blink_counter >= 3000000) {
            blink_counter = 0;
            cursor_visible = !cursor_visible;
            if (cursor_visible) {
                draw_cursor_char('|');
            } else {
                hide_cursor(line_buffer, cursor_index, line_len);
            }
        }

        // 2. Check for keyboard input without freezing the blink loop
        uint8_t key = keyboard_poll();
        if (key == 0) {
            continue;
        }

        // Erase the '|' before moving the cursor or changing text
        hide_cursor(line_buffer, cursor_index, line_len);

        if (key == KEY_LEFT) {
            if (cursor_index > 0) {
                cursor_index--;
                cursor_col--;
            }
        } else if (key == KEY_RIGHT) {
            if (cursor_index < line_len) {
                cursor_index++;
                cursor_col++;
            }
        } else if (key == '\n') {
            putchar('\n');
            line_buffer[line_len] = '\0';

            if (line_len > 0) {
                print("Typed: ");
                print(line_buffer);
                putchar('\n');
            }

            line_len = 0;
            cursor_index = 0;
            print("root> ");
            prompt_start_col = cursor_col;
        } else if (key == '\b') {
            if (cursor_index > 0) {
                for (size_t i = cursor_index - 1; i < line_len - 1; i++) {
                    line_buffer[i] = line_buffer[i + 1];
                }
                line_len--;
                cursor_index--;
                cursor_col--;
                redraw_line(cursor_row, prompt_start_col, line_buffer, line_len);
            }
        } else if (line_len < sizeof(line_buffer) - 1) {
            // Insert character at cursor_index and shift existing characters right
            for (size_t i = line_len; i > cursor_index; i--) {
                line_buffer[i] = line_buffer[i - 1];
            }
            line_buffer[cursor_index] = (char)key;
            line_len++;
            cursor_index++;
            cursor_col++;
            redraw_line(cursor_row, prompt_start_col, line_buffer, line_len);
        }

        // Immediately show '|' at the new position after any keypress
        blink_counter = 0;
        cursor_visible = 1;
        draw_cursor_char('|');
    }
}
