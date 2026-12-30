#include "heap.h"
#include "pmm.h"
#include "vmm.h"
#include "vga.h"

/* Виртуальный диапазон кучи ядра */
#define HEAP_VIRT_BASE  0xFFFF900000000000ULL

/* Заголовок блока кучи (выровнен на 16 байт) */
typedef struct heap_block {
    size_t size;                 /* размер данных (без заголовка) */
    struct heap_block *next;     /* следующий блок в списке */
    uint32_t free;               /* 1 = свободен, 0 = занят */
    uint32_t magic;              /* 0xDEADBEEF для отладки */
} __attribute__((packed, aligned(16))) heap_block_t;

#define HEAP_MAGIC 0xDEADBEEF

static heap_block_t *heap_head = 0;
static uint64_t heap_mapped_end = 0; /* конец замапленного пространства */

/* Подмапить ещё одну страницу по следующему адресу */
static int heap_grow(void) {
    vga_puts("HEAP: grow: before pmm_alloc\n");
    vga_puts("HEAP: grow: before pmm_alloc\n");
    if (!heap_mapped_end)
        heap_mapped_end = HEAP_VIRT_BASE;

    void *pa = pmm_alloc();
    vga_printf("HEAP: grow: pa=%p\n", pa);
    vga_printf("HEAP: grow: pa=%p\n", pa);
    if (!pa) {
        vga_puts("HEAP: out of physical pages!\n");
        return 0;
    }

    vga_puts("HEAP: grow: before vmm_map\n");
    vga_puts("HEAP: grow: before vmm_map\n");
    vmm_map(heap_mapped_end, (uint64_t)pa, PAGE_RW);
    vga_puts("HEAP: grow: after vmm_map\n");
    vga_puts("HEAP: grow: after vmm_map\n");
    heap_mapped_end += PAGE_SIZE;
    return 1;
}

void heap_init(void) {
    vga_puts("HEAP: init start\n");
    /* Подмапить первую страницу */
    heap_grow();

    heap_head = (heap_block_t *)HEAP_VIRT_BASE;
    heap_head->size = PAGE_SIZE - sizeof(heap_block_t);
    heap_head->next = 0;
    heap_head->free = 1;
    heap_head->magic = HEAP_MAGIC;

    vga_puts("HEAP: initialized\n");
}

/* Разбить блок, если он достаточно большой */
static void heap_split(heap_block_t *blk, size_t need) {
    size_t total = blk->size;
    size_t hdr = sizeof(heap_block_t);

    if (total < need + hdr + 16)
        return;

    heap_block_t *next = (heap_block_t *)((uint8_t *)blk + hdr + need);
    next->size = total - need - hdr;
    next->next = blk->next;
    next->free = 1;
    next->magic = HEAP_MAGIC;

    blk->size = need;
    blk->next = next;
}

/* Склеить соседние свободные блоки */
static void heap_coalesce(void) {
    heap_block_t *cur = heap_head;
    while (cur && cur->next) {
        if (cur->free && cur->next->free) {
            /* проверяем, что блоки физически рядом */
            uint8_t *end = (uint8_t *)cur + sizeof(heap_block_t) + cur->size;
            if (end == (uint8_t *)cur->next) {
                cur->size += sizeof(heap_block_t) + cur->next->size;
                cur->next = cur->next->next;
                continue;
            }
        }
        cur = cur->next;
    }
}

void *kmalloc(size_t size) {
    if (size == 0) return 0;
    /* выравниваем до 16 */
    size = (size + 15) & ~((size_t)15);

    while (1) {
        heap_block_t *cur = heap_head;
        while (cur) {
            if (cur->free && cur->size >= size) {
                heap_split(cur, size);
                cur->free = 0;
                return (void *)((uint8_t *)cur + sizeof(heap_block_t));
            }
            cur = cur->next;
        }

        /* не нашли — расширяем кучу и пробуем снова */
        if (!heap_grow())
            return 0;

        /* добавляем новый блок в конец списка */
        cur = heap_head;
        while (cur->next) cur = cur->next;

        heap_block_t *nb = (heap_block_t *)(heap_mapped_end - PAGE_SIZE);
        nb->size = PAGE_SIZE - sizeof(heap_block_t);
        nb->next = 0;
        nb->free = 1;
        nb->magic = HEAP_MAGIC;
        cur->next = nb;
    }
}

void kfree(void *ptr) {
    if (!ptr) return;

    heap_block_t *blk = (heap_block_t *)((uint8_t *)ptr - sizeof(heap_block_t));
    if (blk->magic != HEAP_MAGIC) {
        vga_puts("HEAP: kfree: bad pointer!\n");
        return;
    }
    blk->free = 1;
    heap_coalesce();
}
