#include <stdint.h>
#include <stddef.h>
#include "pci.h"
#include "rtl8139.h"
#include "net.h"

// VGA Text Mode constants 80x25
#define VGA_WIDTH  80
#define VGA_HEIGHT 25
volatile uint16_t* const VGA_MEMORY = (uint16_t*)0xB8000;

#define COLOR_DEFAULT 0x1F
#define COLOR_RED 0x1C
#define COLOR_DIR 0x1B
#define COLOR_FILE 0x17
#define COLOR_EXE 0x1A
#define COLOR_MISC 0x1E

#define KEY_LEFT  0x80
#define KEY_RIGHT 0x81

size_t cursor_row = 0;
size_t cursor_col = 0;
uint8_t terminal_color = COLOR_DEFAULT; // White text on black background

// FOR CHANGING COLOR: BACKGROUND, TEXT in "0x??"
//0	Black	8	Dark Gray
//1	Blue	9	Light Blue
//2	Green	A	Light Green
//3	Cyan	B	Light Cyan
//4	Red	C	Light Red
//5	Magenta	D	Light Magenta
//6	Brown	E	Yellow
//7	Light Gray	F	Bright White


//BASIC PORT IO
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

// FREESTANDING STRING HELPERS
int str_eq(const char* a, const char* b) {
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == *b;
}

int starts_with(const char* str, const char* prefix) {
    while (*prefix) {
        if (*str != *prefix) return 0;
        str++; prefix++;
    }
    return 1;
}

void str_copy(char* dest, const char* src, size_t max_len) {
    size_t i = 0;
    while (i < max_len - 1 && src[i] != '\0') {
        dest[i] = src[i];
        i++;
    }
    dest[i] = '\0';
}

//SCREEN OUTPUT
void disableCursor(void) {
    outb(0x3D4, 0x0A);
    outb(0x3D5, 0x20);
}

void clearScreen(void) {
    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            VGA_MEMORY[y * VGA_WIDTH + x] = ((uint16_t)terminal_color << 8) | ' ';
        }
    }
    cursor_row = 0;
    cursor_col = 0;
}

void scrollSreen(void) {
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

void putChar(char character) {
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
        scrollSreen();
    }
}

void print(const char* str) {
    for (size_t i = 0; str[i] != '\0'; i++) {
        putChar(str[i]);
    }
}

void print_color(const char* str, uint8_t color) {
    uint8_t old = terminal_color;
    terminal_color = color;
    print(str);
    terminal_color = old;
}

//PS2 KEYBOARD
const char scancodeLower[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' '
};

const char scancodeUpper[128] = {
    0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0, ' '
};

int shiftPressed = 0;

uint8_t keyboardPoll(void) {
    if (!(inb(0x64) & 1)) return 0;

    uint8_t scancode = inb(0x60);

    if (scancode == 0xE0) {
        while (!(inb(0x64) & 1)) { }
        uint8_t ext = inb(0x60);
        if (ext == 0x4B) return KEY_LEFT;
        if (ext == 0x4D) return KEY_RIGHT;
        return 0;
    }

    if (scancode == 0x2A || scancode == 0x36) { shiftPressed = 1; return 0; }
    if (scancode == 0xAA || scancode == 0xB6) { shiftPressed = 0; return 0; }
    if (scancode & 0x80) return 0;

    if (scancode < 128) {
        return (uint8_t)(shiftPressed ? scancodeUpper[scancode] : scancodeLower[scancode]);
    }
    return 0;
}
//BASIC FILESYSTEM (IN MEMORY)
#define MAX_NODES 64
#define MAX_NAME  24
#define MAX_DATA  256

typedef struct {
    int used;
    int is_folder;
    int parent;
    char name[MAX_NAME];
    char data[MAX_DATA];
} Node;

Node fs[MAX_NODES];
int current_dir = 0;
int is_sudoted = 0;

void fs_init(void) {
    for (int i = 0; i < MAX_NODES; i++) fs[i].used = 0;

    fs[0].used = 1; fs[0].is_folder = 1; fs[0].parent = 0;
    str_copy(fs[0].name, "/", MAX_NAME);

    fs[1].used = 1; fs[1].is_folder = 1; fs[1].parent = 0;
    str_copy(fs[1].name, "system", MAX_NAME);

    fs[2].used = 1; fs[2].is_folder = 1; fs[2].parent = 0;
    str_copy(fs[2].name, "home", MAX_NAME);
}

int fs_find(const char* name, int dir) {
    for (int i = 1; i < MAX_NODES; i++) {
        if (fs[i].used && fs[i].parent == dir && str_eq(fs[i].name, name)) return i;
    }
    return -1;
}

int fs_alloc(void) {
    for (int i = 1; i < MAX_NODES; i++) {
        if (!fs[i].used) return i;
    }
    return -1;
}

int fs_has_children(int dir) {
    for (int i = 1; i < MAX_NODES; i++) {
        if (fs[i].used && fs[i].parent == dir) return 1;
    }
    return 0;
}

//TERMINAL OUTLINE
void cmd_mkdir(const char* name) {
    if (*name == '\0') { print_color("E: NO FILE OR DIRECTORY NAME CHOSEN\n", COLOR_RED); return; }
    if (fs_find(name, current_dir) != -1) { print_color("Error: Already exists.\n", COLOR_RED); return; }
    int idx = fs_alloc();
    if (idx == -1) { print_color("E: STORAGE FULL\n", COLOR_RED); return; }

    fs[idx].used = 1; fs[idx].is_folder = 1; fs[idx].parent = current_dir;
    str_copy(fs[idx].name, name, MAX_NAME);
    fs[idx].data[0] = '\0';
}

void cmd_rmdir(const char* name) {
    if (*name == '\0') { print("E: NO DIRECTORY CHOSEN\n"); return; }
    int idx = fs_find(name, current_dir);
    if (idx == -1 || !fs[idx].is_folder) { print_color("Error: Folder not found.\n", COLOR_RED); return; }
    if (idx == 1 && !is_sudoted) {
        print_color("Permission denied. Use: sudo Rmdir system\n", COLOR_RED);
        return;
    }
    if (fs_has_children(idx)) { print_color("Error: Folder is not empty.\n", COLOR_RED); return; }
    fs[idx].used = 0;
}

void cmd_file(const char* name) {
    if (*name == '\0') { print("E: NO FILE NAME CHOSEN\n"); return; }
    if (fs_find(name, current_dir) != -1) { print_color("Error: Already exists.\n", COLOR_RED); return; }
    int idx = fs_alloc();
    if (idx == -1) { print_color("Error: Storage full.\n", COLOR_RED); return; }

    fs[idx].used = 1; fs[idx].is_folder = 0; fs[idx].parent = current_dir;
    str_copy(fs[idx].name, name, MAX_NAME);
    str_copy(fs[idx].data, "AG199-OS File Data", MAX_DATA);
}

void cmd_rmfile(const char* name) {
    if (*name == '\0') { print("E: NO FILE SELECTED\n"); return; }
    int idx = fs_find(name, current_dir);
    if (idx == -1 || fs[idx].is_folder) { print_color("Error: File not found.\n", COLOR_RED); return; }
    if (current_dir == 1 && !is_sudoted) {
        print_color("Permission denied. Use: sudo Rmfile <filename>\n", COLOR_MISC);
        return;
    }
    fs[idx].used = 0;
}

void cmd_cd(const char* name) {
    if (*name == '\0') { print("E: EXPECTED COMMAND (SUDO CP <DESTINATION>\n"); return; }
    if (str_eq(name, "/")) { current_dir = 0; return; }
    if (str_eq(name, "..")) { current_dir = fs[current_dir].parent; return; }

    int target_dir = current_dir;
    size_t i = 0;
    if (name[0] == '/') {
        target_dir = 0; //START FROM ROOT
        i = 1;
    }

    char part[MAX_NAME];
    while (name[i] != '\0') {
        size_t j = 0;
        while (name[i] != '\0' && name[i] != '/' && j < MAX_NAME - 1) {
            if (name[i] != '"') part[j++] = name[i];
            i++;
        }
        part[j] = '\0';
        if (name[i] == '/') i++;

        if (part[0] == '\0') continue;
        if (str_eq(part, "..")) {
            target_dir = fs[target_dir].parent;
        } else {
            int idx = fs_find(part, target_dir);
            if (idx == -1 || !fs[idx].is_folder) {
                print_color("Error: Directory not found.\n", COLOR_RED);
                return;
            }
            target_dir = idx;
        }
    }
    current_dir = target_dir;
}


void cmd_ls(void) {
    int count = 0;
    for (int i = 1; i < MAX_NODES; i++) {
        if (fs[i].used && fs[i].parent == current_dir) {
            print_color(fs[i].is_folder ? "[DIR]  " : "[FILE] ", fs[i].is_folder ? COLOR_DIR : COLOR_FILE);
            print(fs[i].name);
            putChar('\n');
            count++;
        }
    }
    if (count == 0) print("(empty)\n");
}

void cmd_cp(const char* args) {
    char src[MAX_NAME], dest[MAX_NAME];
    size_t i = 0, j = 0;

    while (args[i] && args[i] != ' ' && j < MAX_NAME - 1) src[j++] = args[i++];
    src[j] = '\0';
    while (args[i] == ' ') i++;
    j = 0;
    while (args[i] && args[i] != ' ' && j < MAX_NAME - 1) dest[j++] = args[i++];
    dest[j] = '\0';

    if (!src[0] || !dest[0]) { print_color("E: UNKNOWN COMMAND: (SUDO CP <START> <END>\n", COLOR_RED); return; }
    int src_idx = fs_find(src, current_dir);
    if (src_idx == -1 || fs[src_idx].is_folder) { print_color("Error: Source file not found.\n", COLOR_RED); return; }
    if (fs_find(dest, current_dir) != -1) { print_color("Error: Destination already exists.\n", COLOR_RED); return; }

    int new_idx = fs_alloc();
    if (new_idx == -1) { print_color("Error: Storage full.\n", COLOR_RED); return; }

    fs[new_idx].used = 1; fs[new_idx].is_folder = 0; fs[new_idx].parent = current_dir;
    str_copy(fs[new_idx].name, dest, MAX_NAME);
    str_copy(fs[new_idx].data, fs[src_idx].data, MAX_DATA);
}

void cmd_pkg(const char* pkg_name) {
    if (!is_sudoted) {
        print_color("Permission denied. Use: sudo Pkg <package>\n", COLOR_MISC);
        return;
    }
    if (*pkg_name == '\0') { print_color("E: UNKNOWN COMMAND (SUDO PKG ___)\n", COLOR_RED); return; }
    if (str_eq(pkg_name, "calc") || str_eq(pkg_name, "notes") || str_eq(pkg_name, "net")) {
        print("Grabbing package: ");
        print(pkg_name);
        print("...\n");

        if (fs_find(pkg_name, 1) == -1) {
            int idx = fs_alloc();
            if (idx != -1) {
                fs[idx].used = 1; fs[idx].is_folder = 0; fs[idx].parent = 1;
                str_copy(fs[idx].name, pkg_name, MAX_NAME);
                str_copy(fs[idx].data, "Installed Package Binary", MAX_DATA);
            }
        }
        print_color("Installed into /system!\n", COLOR_MISC);
    } else {
        print_color("Package not found. Available: calc, notes, net\n", COLOR_MISC);
    }
}

static int parse_ipv4(const char *str, uint8_t out_ip[4]) {
    int part = 0;
    uint32_t val = 0;
    int has_digit = 0;

    for (int i = 0; str[i] != '\0'; i++) {
        char c = str[i];
        if (c >= '0' && c <= '9') {
            val = val * 10 + (uint32_t)(c - '0');
            if (val > 255) return 0;
            has_digit = 1;
        } else if (c == '.') {
            if (!has_digit || part >= 3) return 0;
            out_ip[part++] = (uint8_t)val;
            val = 0;
            has_digit = 0;
        } else {
            return 0;
        }
    }
    if (!has_digit || part != 3) return 0;
    out_ip[3] = (uint8_t)val;
    return 1;
}

static void print_u8(uint8_t n) {
    char buf[4];
    int i = 0;
    if (n == 0) {
        putChar('0');
        return;
    }
    while (n > 0) {
        buf[i++] = '0' + (n % 10);
        n /= 10;
    }
    while (i > 0) {
        putChar(buf[--i]);
    }
}

static void print_ip(const uint8_t ip[4]) {
    for (int i = 0; i < 4; i++) {
        print_u8(ip[i]);
        if (i < 3) putChar('.');
    }
}

void cmd_ping(const char *arg) {
    while (*arg == ' ') arg++;
    if (*arg == '\0') {
        print_color("E: NO WEB ADRESS SELECTED\n", COLOR_RED);
        return;
    }

    uint8_t target_ip[4];
    if (!parse_ipv4(arg, target_ip)) {
        print("Finding: ");
        print(arg);
        print("...\n");
        if (!net_dns_resolve(arg, target_ip)) {
            print_color("ping: Could not connect to host:", COLOR_RED);
            print_color(arg, COLOR_RED);
            print("\n");
            return;
        }
    }

    print("Pinging IP: ");
    print_ip(target_ip);
    print("...\n");

    for (int i = 0; i < 4; i++) {
        if (net_ping(target_ip)) {
            print("Reply from ");
            print_ip(target_ip);
            print(": bytes=16 TTL=64\n");
        } else {
            print_color("E: Connection timed out\n", COLOR_RED);
            break;
        }
    }
}

// COMMAND_ROUTING
void execute_command(const char* input) {
    while (*input == ' ') input++;
    if (*input == '\0') return;

    if (starts_with(input, "sudo ")) {
        is_sudoted = 1;
        execute_command(input + 5);
        is_sudoted = 0;
    } else if (str_eq(input, "sudo"))  { print_color("sudo: Error Line 1:6: Expected Operation. (/help for command list)\n", COLOR_RED); }
    else if (starts_with(input, "pkg ")) { cmd_pkg(input + 4); }
    else if (str_eq(input, "pkg"))       { cmd_pkg(""); }
    else if (starts_with(input, "mkdir ")) { cmd_mkdir(input + 6); }
    else if (str_eq(input, "mkdir"))     { cmd_mkdir(""); }
    else if (starts_with(input, "rmdir ")) { cmd_rmdir(input + 6); }
    else if (str_eq(input, "rmdir"))     { cmd_rmdir(""); }
    else if (starts_with(input, "file "))  { cmd_file(input + 5); }
    else if (str_eq(input, "file"))      { cmd_file(""); }
    else if (starts_with(input, "rmfile ")) { cmd_rmfile(input + 7); }
    else if (str_eq(input, "rmfile"))    { cmd_rmfile(""); }
    else if (starts_with(input, "cd "))  { cmd_cd(input + 5); }
    else if (str_eq(input, "cd"))      { cmd_cd(""); }
    else if (str_eq(input, "ls"))       { cmd_ls(); }
    else if (starts_with(input, "ping ")) { cmd_ping(input + 5); }
    else if (str_eq(input, "ping"))       { cmd_ping(""); }
    else if (str_eq(input, "/help")) {
        print("Commands:\n");
        print("  sudo <cmd>     - Run command with permission\n");
        print("  pkg <name>     - Grab package (calc, notes, net)\n");
        print("  mkdir <dir>    - Create a folder\n");
        print("  rmdir <dir>    - Remove an empty folder\n");
        print("  file <name>    - Create a file\n");
        print("  rmfile <name>  - Remove a file\n");
        print("  cd <path>      - Go to folder (e.g. /system, .., /)\n");
        print("  ls             - List files and folders here\n");
        print("  cp <src> <dst> - Copy a file\n");
        print("  ping <host>    - Ping an IP or website\n");
    }
    else if (starts_with(input, "cp "))    { cmd_cp(input + 3); }
    else if (str_eq(input, "cp"))        { cmd_cp(""); }
    else {
        print_color("Sudo: Unknown command ", COLOR_RED);
        print(input);
        putChar('\n');
    }
}


void print_prompt(void) {
    print("root@host");
    if (current_dir != 0) {
        print(":");
        print(fs[current_dir].name);
    }
    print("# ");
}

// DRAW _ CURSOR
void draw_cursor_char(char ch) {
    VGA_MEMORY[cursor_row * VGA_WIDTH + cursor_col] = ((uint16_t)terminal_color << 8) | (uint8_t)ch;
}

void hide_cursor(const char* buffer, size_t cursor_index, size_t line_len) {
    char under = (cursor_index < line_len) ? buffer[cursor_index] : ' ';
    draw_cursor_char(under);
}

void redraw_line(size_t start_row, size_t start_col, const char* buffer, size_t line_len) {
    for (size_t i = 0; i <= line_len; i++) {
        size_t pos = start_row * VGA_WIDTH + start_col + i;
        char ch = (i < line_len) ? buffer[i] : ' ';
        VGA_MEMORY[pos] = ((uint16_t)terminal_color << 8) | (uint8_t)ch;
    }
}

//KERNAL ENTRY POINT
void kernel_main(void) {
    disableCursor();
    clearScreen();
    fs_init();

    
    uint32_t nic_io_base = pci_find_rtl8139();
    if (nic_io_base != 0) {
        rtl8139_init(nic_io_base);
        print_color("RTL8139 Initialized!\n", COLOR_MISC);

        uint8_t gw[4] = {8, 8, 8, 8,};
        if (net_ping(gw)) {
            print_color("PING TEST: 8.8.8.8 (google.com): SUCCESS\n", COLOR_MISC);
        } else {
            print_color("PING TEST: 8.8.8.8 (google.com) : TIMEOUT\n", COLOR_RED);
        }
    } else {
        print_color("E: NO RTL8139 NIC FOUND.\n", COLOR_RED);
    }


    print("Saturn OS PING TEST:\n");
    print("Commands: Sudo, Pkg, Mkdir, Rmdir, File, Rmfile, cd, ls, Cp\n\n");
    print_prompt();

    char line_buffer[64];
    size_t line_len = 0;
    size_t cursor_index = 0;
    size_t prompt_start_col = cursor_col;

    uint32_t blink_counter = 0;
    int cursor_visible = 1;
    draw_cursor_char('_');

    while (1) {
        blink_counter++;
        if (blink_counter >= 3000000) {
            blink_counter = 0;
            cursor_visible = !cursor_visible;
            if (cursor_visible) {
                draw_cursor_char('_');
            } else {
                hide_cursor(line_buffer, cursor_index, line_len);
            }
        }

        uint8_t key = keyboardPoll();
        if (key == 0) continue;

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
            putChar('\n');
            line_buffer[line_len] = '\0';
            execute_command(line_buffer);

            line_len = 0;
            cursor_index = 0;
            print_prompt();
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
            for (size_t i = line_len; i > cursor_index; i--) {
                line_buffer[i] = line_buffer[i - 1];
            }
            line_buffer[cursor_index] = (char)key;
            line_len++;
            cursor_index++;
            cursor_col++;
            redraw_line(cursor_row, prompt_start_col, line_buffer, line_len);
        }

        blink_counter = 0;
        cursor_visible = 1;
        draw_cursor_char('_');
    }
}
