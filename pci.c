//Still AI need fix

#include "pci.h"
#include "io.h"

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

static uint32_t pci_read(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t address = (uint32_t)((bus << 16) | (slot << 11) |
                                  (func << 8) | (offset & 0xFC) | 0x80000000);
    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA);
}

static void pci_write(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t value) {
    uint32_t address = (uint32_t)((bus << 16) | (slot << 11) |
                                  (func << 8) | (offset & 0xFC) | 0x80000000);
    outl(PCI_CONFIG_ADDRESS, address);
    outl(PCI_CONFIG_DATA, value);
}

uint32_t pci_find_rtl8139(void) {
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint32_t id = pci_read(bus, slot, 0, 0x00);
            uint16_t vendor = id & 0xFFFF;
            uint16_t device = (id >> 16) & 0xFFFF;

            // Realtek RTL8139 Vendor ID = 0x10EC, Device ID = 0x8139
            if (vendor == 0x10EC && device == 0x8139) {
                // Enable Bus Mastering (bit 2 of PCI Command Register at 0x04)
                uint32_t cmd = pci_read(bus, slot, 0, 0x04);
                pci_write(bus, slot, 0, 0x04, cmd | 0x04);

                // Read BAR0 (I/O Base Address) at offset 0x10 and mask off lowest 2 bits
                uint32_t bar0 = pci_read(bus, slot, 0, 0x10);
                return bar0 & ~0x3;
            }
        }
    }
    return 0; // Not found
}
