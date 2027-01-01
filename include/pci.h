#ifndef PCI_H
#define PCI_H
#include <stdint.h>

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off);
void pci_list(void);

#endif
