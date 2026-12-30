#include "elf.h"
#include "pmm.h"
#include "vmm.h"
#include "vga.h"

uint64_t elf_load_ex(const void *data, uint64_t size, uint64_t base_vaddr, int user) {
    if (size < sizeof(Elf64_Ehdr)) {
        vga_puts("ELF: too small\n");
        return 0;
    }

    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)data;
    if (*(const uint32_t *)eh->e_ident != ELF_MAGIC) {
        vga_puts("ELF: bad magic\n");
        return 0;
    }
    if (eh->e_ident[4] != 2) {
        vga_puts("ELF: not 64-bit\n");
        return 0;
    }
    if (eh->e_machine != 62) {
        vga_puts("ELF: not x86-64\n");
        return 0;
    }
    if (eh->e_phnum == 0 || eh->e_phentsize != sizeof(Elf64_Phdr)) {
        vga_puts("ELF: bad program headers\n");
        return 0;
    }

    const Elf64_Phdr *ph = (const Elf64_Phdr *)((const uint8_t *)data + eh->e_phoff);

    for (uint16_t i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD)
            continue;

        uint64_t vaddr = ph[i].p_vaddr + base_vaddr;
        uint64_t memsz = ph[i].p_memsz;
        uint64_t filesz = ph[i].p_filesz;

        uint64_t page_start = vaddr & ~0xFFFULL;
        uint64_t page_end   = (vaddr + memsz + 0xFFF) & ~0xFFFULL;

        for (uint64_t p = page_start; p < page_end; p += PAGE_SIZE) {
            void *pa = pmm_alloc();
            if (!pa) {
                vga_puts("ELF: out of memory\n");
                return 0;
            }
            uint64_t flags = PAGE_RW;
            if (user) flags |= PAGE_USER;
            vmm_map(p, (uint64_t)pa, flags);
        }

        uint8_t *dst = (uint8_t *)vaddr;
        const uint8_t *src = (const uint8_t *)data + ph[i].p_offset;
        for (uint64_t j = 0; j < filesz; j++)
            dst[j] = src[j];

        for (uint64_t j = filesz; j < memsz; j++)
            dst[j] = 0;
    }

    return eh->e_entry + base_vaddr;
}

uint64_t elf_load(const void *data, uint64_t size, uint64_t base_vaddr) {
    return elf_load_ex(data, size, base_vaddr, 0);
}
