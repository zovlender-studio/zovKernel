#ifndef AHCI_H
#define AHCI_H
#include <stdint.h>

#define BLOCK_SIZE 4096

struct disk {
    uint64_t regs;          /* регистры порта */
    uint64_t sectors;
    int port, is_qemu;
    char model[41];
};

int ahci_disks(struct disk *out, int max);                  /* сколько найдено */
int ahci_read_block(const struct disk *d, uint32_t n, void *buf);   /* 1 = ок */
int ahci_write_block(const struct disk *d, uint32_t n, const void *buf);
void ahci_info(void);

#endif
