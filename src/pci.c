/* PCI: конфигурационное пространство через порты 0xCF8 / 0xCFC */
#include "pci.h"
#include "vga.h"

static inline void out32(uint16_t port, uint32_t v) {
    __asm__ volatile ("outl %0, %1" : : "a"(v), "Nd"(port));
}

static inline uint32_t in32(uint16_t port) {
    uint32_t v;
    __asm__ volatile ("inl %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off) {
    out32(0xCF8, 0x80000000u | ((uint32_t)bus << 16) | ((uint32_t)dev << 11) |
                 ((uint32_t)fn << 8) | (off & 0xFC));
    return in32(0xCFC);
}

void pci_write32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off, uint32_t v) {
    out32(0xCF8, 0x80000000u | ((uint32_t)bus << 16) | ((uint32_t)dev << 11) |
                 ((uint32_t)fn << 8) | (off & 0xFC));
    out32(0xCFC, v);
}

int pci_find(uint32_t cls, int *bus, int *dev, int *fn) {
    for (int b = 0; b < 256; b++)
        for (int d = 0; d < 32; d++)
            for (int f = 0; f < 8; f++) {
                if ((pci_read32(b, d, f, 0) & 0xFFFF) != 0xFFFF &&
                    (pci_read32(b, d, f, 0x08) >> 8) == cls) {
                    *bus = b; *dev = d; *fn = f;
                    return 1;
                }
                if (f == 0 && !(pci_read32(b, d, 0, 0x0C) & 0x00800000))
                    break;
            }
    return 0;
}

static const char *pci_name(uint32_t cls) {
    switch (cls >> 8) {             /* класс, подкласс, интерфейс */
    case 0x010601: return "SATA AHCI";
    case 0x010802: return "NVMe";
    case 0x0C0330: return "USB xHCI";
    case 0x0C0320: return "USB EHCI";
    }
    switch (cls >> 24) {
    case 0x01: return "storage";
    case 0x02: return "network";
    case 0x03: return "display";
    case 0x04: return "multimedia";
    case 0x06: return "bridge";
    case 0x0C: return "serial bus";
    default:   return "other";
    }
}

void pci_list(void) {
    for (int bus = 0; bus < 256; bus++)
        for (int dev = 0; dev < 32; dev++) {
            int funcs = 1;
            for (int fn = 0; fn < funcs; fn++) {
                uint32_t id = pci_read32(bus, dev, fn, 0x00);
                if ((id & 0xFFFF) == 0xFFFF)
                    continue;
                if (fn == 0 && (pci_read32(bus, dev, 0, 0x0C) & 0x00800000))
                    funcs = 8;      /* многофункциональное устройство */
                uint32_t cls = pci_read32(bus, dev, fn, 0x08);
                vga_printf("%u:%u.%u  %x:%x  %s\n",
                           (unsigned)bus, (unsigned)dev, (unsigned)fn,
                           (unsigned)(id & 0xFFFF), (unsigned)(id >> 16),
                           pci_name(cls));
            }
        }
}
