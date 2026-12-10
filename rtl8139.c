#include "rtl8139.h"
#include "io.h"

#define RX_BUF_SIZE (8192 + 16 + 1500)

static uint32_t rtl_io_base = 0;
static uint8_t rx_buffer[RX_BUF_SIZE] __attribute__((aligned(4)));
static uint16_t rx_offset = 0;
static uint8_t tx_cur = 0;

uint8_t rtl_mac[6];

// RTL8139 transmit registers (4 descriptors: 0x20..0x2C for status, 0x10..0x1C for address)
static const uint8_t tx_status_regs[4] = {0x10, 0x14, 0x18, 0x1C};
static const uint8_t tx_addr_regs[4]   = {0x20, 0x24, 0x28, 0x2C};

void rtl8139_init(uint32_t io_base) {
    rtl_io_base = io_base;

    // 1. Power on the RTL8139 (write 0x00 to CONFIG_1 at 0x52)
    outb(rtl_io_base + 0x52, 0x00);

    // 2. Software reset (write 0x10 to CMD at 0x37 and wait for bit 4 to clear)
    outb(rtl_io_base + 0x37, 0x10);
    while ((inb(rtl_io_base + 0x37) & 0x10) != 0) {
        // Wait for reset to finish
    }

    // 3. Set Receive Buffer physical address (RBSTART at 0x30)
    outl(rtl_io_base + 0x30, (uint32_t)rx_buffer);

    // 4. Enable Transmitter (bit 2) and Receiver (bit 3) -> 0x0C
    outb(rtl_io_base + 0x37, 0x0C);

    // 5. Configure Receive Control Register (RCR at 0x44):
    // Accept Broadcast (0x08), Multicast (0x04), Physical Match (0x02), All Packets (0x01) + WRAP (0x80)
    outl(rtl_io_base + 0x44, 0x8F);

    // 6. Read the 6-byte hardware MAC address from registers 0x00..0x05
    for (int i = 0; i < 6; i++) {
        rtl_mac[i] = inb(rtl_io_base + i);
    }
}

void rtl8139_send_packet(const void *data, uint16_t len) {
    if (rtl_io_base == 0 || len > 1792) return;

    // Point the current TX descriptor to the packet buffer
    outl(rtl_io_base + tx_addr_regs[tx_cur], (uint32_t)data);

    // Write packet length to TX status register (clears OWN bit to start transmission)
    outl(rtl_io_base + tx_status_regs[tx_cur], (uint32_t)len);

    // Cycle through the 4 TX descriptors (0 -> 1 -> 2 -> 3 -> 0)
    tx_cur = (tx_cur + 1) % 4;
}

int rtl8139_receive_packet(void *buffer, uint16_t max_len) {
    if (rtl_io_base == 0) return 0;

    // Check if Receive Buffer is Empty (bit 0 of CMD register 0x37 == 1 means empty)
    if ((inb(rtl_io_base + 0x37) & 0x01) != 0) {
        return 0;
    }

    // Each received packet in rx_buffer starts with a 4-byte header: [status (2B)][length (2B)]
    uint16_t *header = (uint16_t *)(rx_buffer + rx_offset);
    uint16_t status = header[0];
    uint16_t pkt_len = header[1]; // Includes 4-byte Ethernet CRC at the end

    if (!(status & 0x01) || pkt_len < 4 || pkt_len > 1518) {
        return 0;
    }

    uint16_t copy_len = pkt_len - 4; // Strip trailing 4-byte CRC
    if (copy_len > max_len) copy_len = max_len;

    uint8_t *src = rx_buffer + rx_offset + 4;
    uint8_t *dst = (uint8_t *)buffer;
    for (uint16_t i = 0; i < copy_len; i++) {
        dst[i] = src[i];
    }

    // Advance rx_offset (4-byte header + packet length, aligned up to 4 bytes)
    rx_offset = (rx_offset + pkt_len + 4 + 3) & ~3;
    if (rx_offset >= 8192) {
        rx_offset -= 8192;
    }

    // Tell the RTL8139 hardware where we read up to (CAPR register at 0x38, minus 0x10)
    uint16_t capr = (uint16_t)(rx_offset - 0x10);
    outb(rtl_io_base + 0x38, capr & 0xFF);
    outb(rtl_io_base + 0x39, (capr >> 8) & 0xFF);

    return copy_len;
}
