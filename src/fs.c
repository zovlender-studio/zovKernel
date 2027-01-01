/* zovFS v1: | суперблок | битмап | inode x8 | данные |, один корневой каталог */
#include "fs.h"
#include "ahci.h"
#include "vga.h"
#include <stdint.h>

#define INODE_BLOCKS 8
#define BITMAP_BLK   1
#define INODE_BLK    2
#define DATA_BLK     (INODE_BLK + INODE_BLOCKS)
#define NDIRECT      12
#define NINODES      (INODE_BLOCKS * BLOCK_SIZE / 128)
#define NENTRIES     (BLOCK_SIZE / 64)
#define MAX_BLOCKS   (BLOCK_SIZE * 8)       /* один блок битмапа: 128 МБ */

struct super { char magic[8]; uint32_t version, blocks; };
struct inode { uint32_t type, size, direct[NDIRECT], indirect, rsv[17]; };
struct entry { uint32_t inode; char name[60]; };

static struct disk disk;
static uint32_t nblocks;
static uint8_t block[BLOCK_SIZE], bitmap[BLOCK_SIZE], ibuf[BLOCK_SIZE];
static struct entry dir[NENTRIES];

static int magic_ok(const uint8_t *b) {
    const char *m = "ZOVFS";
    for (int i = 0; i < 6; i++) if (b[i] != (uint8_t)m[i]) return 0;
    return 1;
}

static void zero(void *p, int n) { for (int i = 0; i < n; i++) ((uint8_t *)p)[i] = 0; }

static int name_eq(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

static struct inode *load_inode(uint32_t n) {
    if (n >= NINODES || !ahci_read_block(&disk, INODE_BLK + n / 32, ibuf)) return 0;
    return (struct inode *)ibuf + n % 32;
}

static int save_inode(uint32_t n) {
    return ahci_write_block(&disk, INODE_BLK + n / 32, ibuf);
}

/* ищет диск с zovFS и читает корневой каталог и битмап */
static int mount(void) {
    struct disk d[8];
    int n = ahci_disks(d, 8);
    for (int i = 0; i < n; i++) {
        if (!ahci_read_block(&d[i], 0, block) || !magic_ok(block)) continue;
        disk = d[i];
        nblocks = ((struct super *)block)->blocks;
        struct inode *root = load_inode(0);
        if (nblocks > MAX_BLOCKS || !root || root->direct[0] < DATA_BLK ||
            root->direct[0] >= nblocks ||
            !ahci_read_block(&disk, root->direct[0], dir) ||
            !ahci_read_block(&disk, BITMAP_BLK, bitmap))
            break;
        return 1;
    }
    vga_puts("no zovFS disk (try mkfs)\n");
    return 0;
}

void fs_mkfs(void) {
    struct disk d[8];
    int n = ahci_disks(d, 8);
    for (int i = 0; i < n; i++) {
        /* только диск QEMU без таблицы разделов: 55 AA = чужие данные */
        if (!d[i].is_qemu || !ahci_read_block(&d[i], 0, block)) continue;
        if (block[510] == 0x55 && block[511] == 0xAA) continue;
        disk = d[i];
        uint64_t total = disk.sectors / 8;
        nblocks = total > MAX_BLOCKS ? MAX_BLOCKS : total;
        if (nblocks <= DATA_BLK + 1) continue;

        int ok = 1;
        zero(block, BLOCK_SIZE);
        for (int b = 0; b < INODE_BLOCKS; b++)
            ok &= ahci_write_block(&disk, INODE_BLK + b, block);
        ok &= ahci_write_block(&disk, DATA_BLK, block);     /* корневой каталог */

        zero(ibuf, BLOCK_SIZE);
        struct inode *root = (struct inode *)ibuf;
        root->type = 2;
        root->size = BLOCK_SIZE;
        root->direct[0] = DATA_BLK;
        ok &= save_inode(0);

        zero(bitmap, BLOCK_SIZE);
        for (int b = 0; b <= DATA_BLK; b++) bitmap[b / 8] |= 1 << (b % 8);
        ok &= ahci_write_block(&disk, BITMAP_BLK, bitmap);

        struct super *s = (struct super *)block;            /* суперблок последним */
        const char *m = "ZOVFS";
        for (int k = 0; k < 6; k++) s->magic[k] = m[k];
        s->version = 1;
        s->blocks = nblocks;
        ok &= ahci_write_block(&disk, 0, block);

        if (ok) vga_printf("zovFS created on port %d, %u blocks\n",
                           disk.port, (unsigned)nblocks);
        else vga_puts("mkfs: write error\n");
        return;
    }
    vga_puts("mkfs: no blank QEMU disk\n");
}

static struct entry *lookup(const char *name) {
    for (int i = 0; i < NENTRIES; i++)
        if (dir[i].inode && name_eq(dir[i].name, name)) return &dir[i];
    return 0;
}

void fs_ls(void) {
    if (!mount()) return;
    for (int i = 0; i < NENTRIES; i++) {
        if (!dir[i].inode) continue;
        struct inode *ino = load_inode(dir[i].inode);
        dir[i].name[59] = 0;
        vga_printf("%u\t%s\n", ino ? (unsigned)ino->size : 0u, dir[i].name);
    }
}

void fs_cat(const char *name) {
    if (!mount()) return;
    struct entry *e = lookup(name);
    struct inode *ino = e ? load_inode(e->inode) : 0;
    if (!ino) { vga_puts("cat: no such file\n"); return; }
    uint32_t left = ino->size;
    for (int i = 0; i < NDIRECT && left; i++) {
        if (ino->direct[i] >= nblocks ||
            !ahci_read_block(&disk, ino->direct[i], block)) {
            vga_puts("cat: read error\n");
            return;
        }
        for (int k = 0; k < BLOCK_SIZE && left; k++, left--) vga_putc(block[k]);
    }
    vga_putc('\n');
}

static void free_block(uint32_t b) {
    if (b >= DATA_BLK && b < nblocks) bitmap[b / 8] &= ~(1 << (b % 8));
}

int fs_read(const char *name, uint8_t *buf, uint32_t max) {
    if (!mount()) return -1;
    struct entry *e = lookup(name);
    struct inode *ino = e ? load_inode(e->inode) : 0;
    if (!ino || ino->size > max || ino->size > FS_MAX_FILE) return -1;
    uint32_t size = ino->size, done = 0;
    for (int i = 0; done < size; i++) {
        if (ino->direct[i] < DATA_BLK || ino->direct[i] >= nblocks ||
            !ahci_read_block(&disk, ino->direct[i], block))
            return -1;
        for (int k = 0; k < BLOCK_SIZE && done < size; k++) buf[done++] = block[k];
    }
    return size;
}

void fs_rm(const char *name) {
    if (!mount()) return;
    struct entry *e = lookup(name);
    uint32_t n = e ? e->inode : 0;
    struct inode *ino = n ? load_inode(n) : 0;
    if (!ino) { vga_puts("rm: no such file\n"); return; }
    for (int i = 0; i < NDIRECT; i++) free_block(ino->direct[i]);
    zero(ino, sizeof(*ino));
    zero(e, sizeof(*e));

    /* сначала убираем имя и inode, блоки освобождаем последними */
    int ok = save_inode(n);
    struct inode *root = load_inode(0);
    ok = ok && root && ahci_write_block(&disk, root->direct[0], dir) &&
         ahci_write_block(&disk, BITMAP_BLK, bitmap);
    if (!ok) vga_puts("rm: disk error\n");
}

static uint32_t alloc_block(void) {
    for (uint32_t b = DATA_BLK; b < nblocks; b++)
        if (!(bitmap[b / 8] & (1 << (b % 8)))) {
            bitmap[b / 8] |= 1 << (b % 8);
            return b;
        }
    return 0;
}

static uint32_t free_inode(void) {
    for (uint32_t n = 1; n < NINODES; n++) {
        struct inode *ino = load_inode(n);
        if (ino && !ino->type) return n;
    }
    return 0;
}

int fs_save(const char *name, const uint8_t *data, uint32_t size) {
    int len = 0;
    while (name[len] && name[len] != ' ' && len < 60) len++;
    if (!len || len > 59 || name[len] || size > FS_MAX_FILE || !mount())
        return 0;

    struct entry *e = lookup(name);
    uint32_t n;
    if (e) {                                    /* замена: старые блоки свободны */
        n = e->inode;
        struct inode *old = load_inode(n);
        if (!old) return 0;
        for (int i = 0; i < NDIRECT; i++) free_block(old->direct[i]);
    } else {
        for (int i = 0; i < NENTRIES && !e; i++)
            if (!dir[i].inode) e = &dir[i];
        n = free_inode();
        if (!e || !n) return 0;
    }

    uint32_t blocks[NDIRECT] = {0};
    uint32_t count = (size + BLOCK_SIZE - 1) / BLOCK_SIZE;
    for (uint32_t i = 0; i < count; i++)
        if (!(blocks[i] = alloc_block()))
            return 0;                           /* на диске ещё ничего не меняли */

    for (uint32_t i = 0; i < count; i++) {
        zero(block, BLOCK_SIZE);
        for (uint32_t k = 0; k < BLOCK_SIZE && i * BLOCK_SIZE + k < size; k++)
            block[k] = data[i * BLOCK_SIZE + k];
        if (!ahci_write_block(&disk, blocks[i], block)) return 0;
    }

    struct inode *ino = load_inode(n);
    if (!ino) return 0;
    zero(ino, sizeof(*ino));
    ino->type = 1;
    ino->size = size;
    for (int i = 0; i < NDIRECT; i++) ino->direct[i] = blocks[i];
    e->inode = n;
    for (int i = 0; i < 60; i++) e->name[i] = i < len ? name[i] : 0;

    struct inode *root;
    return ahci_write_block(&disk, BITMAP_BLK, bitmap) && save_inode(n) &&
           (root = load_inode(0)) && ahci_write_block(&disk, root->direct[0], dir);
}

void fs_write(const char *args) {
    char name[60];
    int len = 0;
    while (*args && *args != ' ' && len < 59) name[len++] = *args++;
    name[len] = 0;
    if (!len || (*args && *args != ' ')) {
        vga_puts("usage: write <name> <text> (name up to 59 chars)\n");
        return;
    }
    if (*args == ' ') args++;
    uint32_t size = 0;
    while (args[size]) size++;
    if (!fs_save(name, (const uint8_t *)args, size))
        vga_puts("write: failed\n");
}
