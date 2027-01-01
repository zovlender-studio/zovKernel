/* Минимальный AHCI: опрос вместо прерываний, один слот команд, блоки по 4 КБ */
#include "ahci.h"
#include "pci.h"
#include "vga.h"
#include <stdint.h>

#define PX_CLB  0x00
#define PX_CLBU 0x04
#define PX_FB   0x08
#define PX_FBU  0x0C
#define PX_IS   0x10
#define PX_CMD  0x18
#define PX_TFD  0x20
#define PX_SIG  0x24
#define PX_SSTS 0x28
#define PX_SERR 0x30
#define PX_CI   0x38

#define CMD_ST  (1u << 0)
#define CMD_FRE (1u << 4)
#define CMD_FR  (1u << 14)
#define CMD_CR  (1u << 15)

#define TIMEOUT 50000000u

struct cmd_header { uint32_t flags, prdbc, ctba, ctbau, rsv[4]; };
struct prd        { uint32_t dba, dbau, rsv, dbc; };
struct cmd_table  { uint8_t cfis[64], acmd[16], rsv[48]; struct prd prdt[1]; };

/* ядро замаплено один к одному: виртуальный адрес = физический */
static struct cmd_header cmd_list[32] __attribute__((aligned(1024)));
static uint8_t fis_area[256]          __attribute__((aligned(256)));
static struct cmd_table table         __attribute__((aligned(128)));
static uint8_t dma[BLOCK_SIZE]        __attribute__((aligned(4096)));

static uint32_t rd(uint64_t a) { return *(volatile uint32_t *)a; }
static void wr(uint64_t a, uint32_t v) { *(volatile uint32_t *)a = v; }

/* ждём, пока биты mask обнулятся */
static int wait_clear(uint64_t reg, uint32_t mask) {
    for (uint32_t i = 0; i < TIMEOUT; i++) {
        if (!(rd(reg) & mask)) return 1;
        __asm__ volatile ("pause");
    }
    return 0;
}

static int port_start(uint64_t p) {
    wr(p + PX_CMD, rd(p + PX_CMD) & ~CMD_ST);
    if (!wait_clear(p + PX_CMD, CMD_CR)) return 0;
    wr(p + PX_CMD, rd(p + PX_CMD) & ~CMD_FRE);
    if (!wait_clear(p + PX_CMD, CMD_FR)) return 0;

    wr(p + PX_CLB, (uint32_t)(uint64_t)cmd_list);
    wr(p + PX_CLBU, (uint32_t)((uint64_t)cmd_list >> 32));
    wr(p + PX_FB, (uint32_t)(uint64_t)fis_area);
    wr(p + PX_FBU, (uint32_t)((uint64_t)fis_area >> 32));
    wr(p + PX_SERR, 0xFFFFFFFF);
    wr(p + PX_IS, 0xFFFFFFFF);

    wr(p + PX_CMD, rd(p + PX_CMD) | CMD_FRE);
    if (!wait_clear(p + PX_TFD, 0x88)) return 0;    /* BSY | DRQ */
    wr(p + PX_CMD, rd(p + PX_CMD) | CMD_ST);
    return 1;
}

/* одна команда ATA; данные идут через dma[] */
static int ata(uint64_t p, uint8_t command, uint64_t lba, uint32_t bytes, int write) {
    for (int i = 0; i < 64; i++) table.cfis[i] = 0;
    table.cfis[0] = 0x27;               /* H2D register FIS */
    table.cfis[1] = 0x80;               /* это команда */
    table.cfis[2] = command;
    table.cfis[4] = lba;
    table.cfis[5] = lba >> 8;
    table.cfis[6] = lba >> 16;
    table.cfis[7] = 0x40;               /* режим LBA */
    table.cfis[8] = lba >> 24;
    table.cfis[9] = lba >> 32;
    table.cfis[10] = lba >> 40;
    table.cfis[12] = bytes / 512;

    table.prdt[0].dba = (uint32_t)(uint64_t)dma;
    table.prdt[0].dbau = (uint32_t)((uint64_t)dma >> 32);
    table.prdt[0].rsv = 0;
    table.prdt[0].dbc = bytes ? bytes - 1 : 0;

    /* FIS из 5 dword; W = запись; PRDT есть, только если есть данные */
    cmd_list[0].flags = 5 | (write ? 1u << 6 : 0) | (bytes ? 1u << 16 : 0);
    cmd_list[0].prdbc = 0;
    cmd_list[0].ctba = (uint32_t)(uint64_t)&table;
    cmd_list[0].ctbau = (uint32_t)((uint64_t)&table >> 32);

    __asm__ volatile ("" : : : "memory");
    wr(p + PX_IS, 0xFFFFFFFF);
    wr(p + PX_CI, 1);
    if (!wait_clear(p + PX_CI, 1)) return 0;
    __asm__ volatile ("" : : : "memory");
    return !(rd(p + PX_IS) & (1u << 30)) && !(rd(p + PX_TFD) & 0x01);
}

static int identify(struct disk *d) {
    if (!port_start(d->regs) || !ata(d->regs, 0xEC, 0, 512, 0))
        return 0;
    const uint16_t *id = (const uint16_t *)dma;
    for (int i = 0; i < 20; i++) {      /* байты в словах переставлены */
        d->model[i * 2] = id[27 + i] >> 8;
        d->model[i * 2 + 1] = id[27 + i] & 0xFF;
    }
    int end = 40;
    while (end > 0 && d->model[end - 1] == ' ') end--;
    d->model[end] = 0;
    d->is_qemu = d->model[0] == 'Q' && d->model[1] == 'E' &&
                 d->model[2] == 'M' && d->model[3] == 'U';

    d->sectors = 0;
    for (int i = 3; i >= 0; i--) d->sectors = (d->sectors << 16) | id[100 + i];
    if (!d->sectors) d->sectors = id[60] | ((uint32_t)id[61] << 16);
    return 1;
}

int ahci_disks(struct disk *out, int max) {
    int bus, dev, fn, n = 0;
    if (!pci_find(0x010601, &bus, &dev, &fn))
        return 0;
    /* разрешаем доступ к памяти и DMA */
    pci_write32(bus, dev, fn, 0x04, pci_read32(bus, dev, fn, 0x04) | 0x06);

    uint64_t abar = pci_read32(bus, dev, fn, 0x24) & ~0xFu;
    if (!abar)
        return 0;
    wr(abar + 0x04, rd(abar + 0x04) | (1u << 31));      /* GHC.AE */

    uint32_t ports = rd(abar + 0x0C);
    for (int i = 0; i < 32 && n < max; i++) {
        uint64_t p = abar + 0x100 + 0x80 * i;
        if (!(ports & (1u << i))) continue;
        if ((rd(p + PX_SSTS) & 0x0F) != 3) continue;    /* устройства нет */
        if (rd(p + PX_SIG) != 0x00000101) continue;     /* не SATA-диск */
        out[n].regs = p;
        out[n].port = i;
        if (identify(&out[n])) n++;
    }
    return n;
}

int ahci_read_block(const struct disk *d, uint32_t n, void *buf) {
    if ((uint64_t)n * 8 + 8 > d->sectors) return 0;
    if (!port_start(d->regs) || !ata(d->regs, 0x25, (uint64_t)n * 8, BLOCK_SIZE, 0))
        return 0;
    for (int i = 0; i < BLOCK_SIZE; i++) ((uint8_t *)buf)[i] = dma[i];
    return 1;
}

int ahci_write_block(const struct disk *d, uint32_t n, const void *buf) {
    /* предохранитель: на настоящее железо не пишем */
    if (!d->is_qemu || (uint64_t)n * 8 + 8 > d->sectors) return 0;
    if (!port_start(d->regs)) return 0;
    for (int i = 0; i < BLOCK_SIZE; i++) dma[i] = ((const uint8_t *)buf)[i];
    return ata(d->regs, 0x35, (uint64_t)n * 8, BLOCK_SIZE, 1) &&
           ata(d->regs, 0xEA, 0, 0, 0);                 /* FLUSH CACHE EXT */
}

void ahci_info(void) {
    static struct disk d[8];
    static uint8_t first[BLOCK_SIZE];
    int n = ahci_disks(d, 8);
    if (!n) vga_puts("no SATA disks\n");
    for (int k = 0; k < n; k++) {
        vga_printf("port %d: %s, %u MB\n", d[k].port, d[k].model,
                   (unsigned)(d[k].sectors / 2048));
        if (!ahci_read_block(&d[k], 0, first)) {
            vga_puts("  read failed\n");
            continue;
        }
        vga_puts("  sector 0: ");
        for (int i = 0; i < 48; i++)
            vga_putc(first[i] >= 32 && first[i] < 127 ? first[i] : '.');
        vga_putc('\n');
    }
}
