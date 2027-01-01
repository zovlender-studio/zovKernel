/* запуск ELF-программы из zovFS */
#include "run.h"
#include "fs.h"
#include "elf.h"
#include "pmm.h"
#include "vmm.h"
#include "sched.h"
#include "spinlock.h"
#include "kbd.h"
#include "vga.h"

#define USER_BASE   0x8000000000ULL
#define USER_LIMIT  (USER_BASE + 16 * 1024 * 1024)
#define STACK_VA    0x0000500000000000ULL
#define STACK_PAGES 4

static uint8_t image[FS_MAX_FILE] __attribute__((aligned(16)));

/* кривой файл не должен ронять ядро: всё проверяем до загрузки */
static int valid(uint64_t size) {
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)image;
    if (size < sizeof(*eh) || *(const uint32_t *)eh->e_ident != ELF_MAGIC ||
        eh->e_ident[4] != 2 || eh->e_machine != 62 ||
        eh->e_phentsize != sizeof(Elf64_Phdr) || !eh->e_phnum)
        return 0;
    if (eh->e_phoff > size || eh->e_phnum > (size - eh->e_phoff) / sizeof(Elf64_Phdr))
        return 0;

    const Elf64_Phdr *ph = (const Elf64_Phdr *)(image + eh->e_phoff);
    int entry_ok = 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD) continue;
        if (ph[i].p_offset > size || ph[i].p_filesz > size - ph[i].p_offset ||
            ph[i].p_filesz > ph[i].p_memsz ||
            ph[i].p_vaddr < USER_BASE || ph[i].p_vaddr >= USER_LIMIT ||
            ph[i].p_memsz > USER_LIMIT - ph[i].p_vaddr)
            return 0;
        if (eh->e_entry >= ph[i].p_vaddr &&
            eh->e_entry < ph[i].p_vaddr + ph[i].p_memsz)
            entry_ok = 1;
    }
    return entry_ok;
}

void run_program(const char *name) {
    if (sched_user_alive()) {
        vga_puts("run: a program is already running (user-exit)\n");
        return;
    }
    int size = fs_read(name, image, sizeof(image));
    if (size < 0) { vga_puts("run: cannot read file\n"); return; }
    if (!valid(size)) { vga_puts("run: not a zovKernel program\n"); return; }

    /* пока стоит чужой CR3, переключать задачи нельзя */
    uint64_t flags = irq_save();
    int started = 0;
    uint64_t cr3 = vmm_create_address_space(), old;
    if (cr3) {
        __asm__ volatile ("mov %%cr3, %0" : "=r"(old));
        vmm_switch(cr3);
        uint64_t entry = elf_load_ex(image, size, 0, 1);
        int pages = 0;
        while (entry && pages < STACK_PAGES) {
            void *page = pmm_alloc();
            if (!page) break;
            vmm_map(STACK_VA + pages * PAGE_SIZE, (uint64_t)page, PAGE_RW | PAGE_USER);
            pages++;
        }
        vmm_switch(old);
        if (pages == STACK_PAGES) {
            kbd_flush();
            started = sched_create_user((void (*)(void))entry,
                          STACK_VA + STACK_PAGES * PAGE_SIZE - 16, cr3) >= 0;
        }
        if (!started)
            vga_puts("run: load failed\n");
    } else {
        vga_puts("run: out of memory\n");
    }
    irq_restore(flags);

    /* пока программа жива, клавиатура её: ждём и сразу отдаём процессор */
    while (started && sched_user_alive()) {
        need_resched = 1;
        __asm__ volatile ("sti; hlt");
    }
    kbd_flush();
}
