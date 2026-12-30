#include "pmm.h"
#include "mb2.h"
#include "vga.h"

/* Максимум физической памяти, которую поддерживаем: 4 ГБ = 1M страниц = 128 КБ bitmap */
#define MAX_PAGES (512ULL << 18)        /* 512 ГБ по 4 КБ, битмап 16 МБ */
extern uint8_t _kernel_end[];
static uint8_t bitmap[MAX_PAGES / 8];
static uint64_t total_pages = 0;
static uint64_t free_pages = 0;
static uint64_t highest_page = 0;

static inline void bitmap_set(uint64_t page) {
    bitmap[page / 8] |= (uint8_t)(1 << (page % 8));
}

static inline void bitmap_clear(uint64_t page) {
    bitmap[page / 8] &= (uint8_t)~(1 << (page % 8));
}

static inline int bitmap_test(uint64_t page) {
    return bitmap[page / 8] & (1 << (page % 8));
}

static void reserve(uint64_t from, uint64_t to) {
    for (uint64_t p = from; p < to && p < MAX_PAGES; p++)
        if (!bitmap_test(p)) { bitmap_set(p); free_pages--; }
}

void pmm_init(uint32_t magic, uint32_t mbi_addr) {
    const struct mb2_tag_mmap *m =
        magic == MB2_MAGIC ? mb2_find(mbi_addr, MB2_TAG_MMAP) : 0;
    if (!m) {
        vga_puts("PMM: no multiboot2 memory map\n");
        return;
    }

    for (uint64_t i = 0; i < MAX_PAGES / 8; i++)
        bitmap[i] = 0xFF;

    const uint8_t *e = (const uint8_t *)(m + 1);
    const uint8_t *end = (const uint8_t *)m + m->size;
    for (; e < end; e += m->entry_size) {
        const struct mb2_mmap_entry *r = (const struct mb2_mmap_entry *)e;
        if (r->type != 1) continue;
        uint64_t start = (r->addr + PAGE_SIZE - 1) / PAGE_SIZE;
        uint64_t finish = (r->addr + r->len) / PAGE_SIZE;
        if (finish > MAX_PAGES) finish = MAX_PAGES;
        for (uint64_t p = start; p < finish; p++)
            if (bitmap_test(p)) { bitmap_clear(p); free_pages++; }
        if (finish > highest_page) highest_page = finish;
    }
    total_pages = highest_page;

    /* всё от нуля до конца ядра, минимум 16 МБ */
    uint64_t kend = ((uint64_t)_kernel_end + PAGE_SIZE - 1) / PAGE_SIZE;
    reserve(0, kend > 4096 ? kend : 4096);
    uint32_t mbi_size = *(const uint32_t *)(uintptr_t)mbi_addr;
    reserve(mbi_addr / PAGE_SIZE,
            ((uint64_t)mbi_addr + mbi_size + PAGE_SIZE - 1) / PAGE_SIZE);

    vga_printf("PMM: total %u pages, free %u pages\n",
               (unsigned int)total_pages, (unsigned int)free_pages);
}

void *pmm_alloc(void) {
    for (uint64_t p = 0; p < highest_page; p++) {
        if (!bitmap_test(p)) {
            bitmap_set(p);
            free_pages--;
            return (void *)(p * PAGE_SIZE);
        }
    }
    return 0;
}

void pmm_free(void *addr) {
    uint64_t p = (uint64_t)addr / PAGE_SIZE;
    if (p < highest_page && bitmap_test(p)) {
        bitmap_clear(p);
        free_pages++;
    }
}

uint64_t pmm_total_pages(void) { return total_pages; }
uint64_t pmm_free_pages(void)  { return free_pages; }

void pmm_print_map(uint32_t magic, uint32_t mbi_addr) {
    const struct mb2_tag_mmap *m =
        magic == MB2_MAGIC ? mb2_find(mbi_addr, MB2_TAG_MMAP) : 0;
    if (!m) {
        vga_puts("PMM: no multiboot2 memory map\n");
        return;
    }
    vga_puts("Memory map:\n");
    const uint8_t *e = (const uint8_t *)(m + 1);
    const uint8_t *end = (const uint8_t *)m + m->size;
    for (; e < end; e += m->entry_size) {
        const struct mb2_mmap_entry *r = (const struct mb2_mmap_entry *)e;
        vga_printf("  [%p - %p] %s\n", (void *)r->addr,
                   (void *)(r->addr + r->len),
                   r->type == 1 ? "available" : "reserved");
    }
}
