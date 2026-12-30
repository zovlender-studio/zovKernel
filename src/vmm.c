#include "vmm.h"
#include "pmm.h"
#include "vga.h"

extern uint64_t pml4[512];

static inline uint64_t get_current_pml4(void) {
    uint64_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3 & ~0xFFFULL;
}

static uint64_t *get_next_table(uint64_t *table, uint64_t index, int create, uint64_t flags) {
    if (table[index] & PAGE_PRESENT) {
        if (table[index] & PAGE_HUGE) {
            /* huge page на уровне PD/PDPT — нельзя возвращать как указатель на таблицу */
            return 0;
        }
        return (uint64_t *)(table[index] & ~0xFFFULL);
    }
    if (!create) return 0;

    void *page = pmm_alloc();
    if (!page) {
        vga_puts("VMM: out of memory for page table\n");
        return 0;
    }
    uint64_t *pt = (uint64_t *)page;
    for (int i = 0; i < 512; i++) pt[i] = 0;

    table[index] = ((uint64_t)page) | (flags & 0xFFFULL) | PAGE_PRESENT | PAGE_RW;
    return pt;
}

void vmm_init(void) {
    vga_puts("VMM: initialized (using boot pml4)\n");
}

void vmm_map(uint64_t virt, uint64_t phys, uint64_t flags) {
    uint64_t pml4_i = (virt >> 39) & 0x1FF;
    uint64_t pdpt_i = (virt >> 30) & 0x1FF;
    uint64_t pd_i   = (virt >> 21) & 0x1FF;
    uint64_t pt_i   = (virt >> 12) & 0x1FF;

    uint64_t *root = (uint64_t *)get_current_pml4();

    uint64_t parent_flags = PAGE_PRESENT | PAGE_RW;
    if (flags & PAGE_USER) parent_flags |= PAGE_USER;

    if (root[pml4_i] & PAGE_PRESENT) {
        if (flags & PAGE_USER) root[pml4_i] |= PAGE_USER;
    } else {
        root[pml4_i] = 0;
    }

    uint64_t *pdpt = get_next_table(root, pml4_i, 1, parent_flags);
    if (!pdpt) return;
    if (flags & PAGE_USER) pdpt[pdpt_i] |= PAGE_USER;

    uint64_t *pd = get_next_table(pdpt, pdpt_i, 1, parent_flags);
    if (!pd) return;
    if (flags & PAGE_USER) pd[pd_i] |= PAGE_USER;

    /* если pd[pd_i] — huge page (2MB), разбиваем на PT */
    if (pd[pd_i] & PAGE_PRESENT && (pd[pd_i] & PAGE_HUGE)) {
        uint64_t huge_phys = pd[pd_i] & ~0x1FFFFFULL;
        void *pt_pa = pmm_alloc();
        if (!pt_pa) return;
        uint64_t *pt = (uint64_t *)pt_pa;
        uint64_t base_flags = pd[pd_i] & 0xFFFULL & ~PAGE_HUGE;
        for (int i = 0; i < 512; i++) {
            pt[i] = (huge_phys + (uint64_t)i * PAGE_SIZE) | base_flags | PAGE_PRESENT;
            if (flags & PAGE_USER) pt[i] |= PAGE_USER;
        }
        uint64_t nf = pd[pd_i] & ~0xFFFULL & ~PAGE_HUGE;
        pd[pd_i] = (uint64_t)pt | nf | PAGE_PRESENT | PAGE_RW;
        if (flags & PAGE_USER) pd[pd_i] |= PAGE_USER;
    }

    uint64_t *pt = get_next_table(pd, pd_i, 1, parent_flags);
    if (!pt) return;
    if (flags & PAGE_USER) pt[pt_i] |= PAGE_USER;

    if (virt == 0x400000) {
        vga_printf("VMM: 0x400000 pml4=%x pdpt=%x pd=%x pt=%x flags=%x\n",
                   (unsigned int)root[pml4_i],
                   (unsigned int)pdpt[pdpt_i],
                   (unsigned int)pd[pd_i],
                   (unsigned int)pt[pt_i],
                   (unsigned int)flags);
    }
    pt[pt_i] = (phys & ~0xFFFULL) | (flags & 0xFFFULL) | PAGE_PRESENT;
}

void vmm_unmap(uint64_t virt) {
    uint64_t pml4_i = (virt >> 39) & 0x1FF;
    uint64_t pdpt_i = (virt >> 30) & 0x1FF;
    uint64_t pd_i   = (virt >> 21) & 0x1FF;
    uint64_t pt_i   = (virt >> 12) & 0x1FF;

    uint64_t *root = (uint64_t *)get_current_pml4();
    if (!(root[pml4_i] & PAGE_PRESENT)) return;
    uint64_t *pdpt = (uint64_t *)(root[pml4_i] & ~0xFFFULL);
    if (!(pdpt[pdpt_i] & PAGE_PRESENT)) return;

    uint64_t *pd = (uint64_t *)(pdpt[pdpt_i] & ~0xFFFULL);
    if (!(pd[pd_i] & PAGE_PRESENT)) return;
    if (pd[pd_i] & PAGE_HUGE) return;

    uint64_t *pt = (uint64_t *)(pd[pd_i] & ~0xFFFULL);
    pt[pt_i] = 0;

    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
}

uint64_t vmm_virt_to_phys(uint64_t virt) {
    uint64_t pml4_i = (virt >> 39) & 0x1FF;
    uint64_t pdpt_i = (virt >> 30) & 0x1FF;
    uint64_t pd_i   = (virt >> 21) & 0x1FF;
    uint64_t pt_i   = (virt >> 12) & 0x1FF;
    uint64_t off    = virt & 0xFFF;

    uint64_t *root = (uint64_t *)get_current_pml4();
    if (!(root[pml4_i] & PAGE_PRESENT)) return 0;
    uint64_t *pdpt = (uint64_t *)(root[pml4_i] & ~0xFFFULL);
    if (!(pdpt[pdpt_i] & PAGE_PRESENT)) return 0;

    uint64_t *pd = (uint64_t *)(pdpt[pdpt_i] & ~0xFFFULL);
    if (!(pd[pd_i] & PAGE_PRESENT)) return 0;

    if (pd[pd_i] & PAGE_HUGE) {
        return (pd[pd_i] & ~0x1FFFFFULL) + (virt & 0x1FFFFF);
    }

    uint64_t *pt = (uint64_t *)(pd[pd_i] & ~0xFFFULL);
    if (!(pt[pt_i] & PAGE_PRESENT)) return 0;

    return (pt[pt_i] & ~0xFFFULL) + off;
}

uint64_t vmm_get_pml4(void) {
    return get_current_pml4();
}

uint64_t vmm_create_address_space(void) {
    void *new_pml4_pa = pmm_alloc();
    if (!new_pml4_pa) return 0;

    uint64_t *new_pml4 = (uint64_t *)new_pml4_pa;
    for (int i = 0; i < 512; i++)
        new_pml4[i] = pml4[i];

    return (uint64_t)new_pml4_pa;
}

void vmm_switch(uint64_t cr3) {
    __asm__ volatile ("mov %0, %%cr3" : : "r"(cr3) : "memory");
}
