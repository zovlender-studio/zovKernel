#ifndef PCI_H
#define PCI_H
#include <stdint.h>

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off);
void pci_write32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off, uint32_t v);
int pci_find(uint32_t cls, int *bus, int *dev, int *fn);   /* класс<<16|подкласс<<8|интерфейс */
void pci_list(void);

#endif
