#include "idt.h"
#include "vga.h"
#include "pic.h"
#include "kbd.h"
#include "pmm.h"
#include "cmd.h"
#include "vmm.h"
#include "heap.h"
#include "gdt.h"
#include "sched.h"
#include "elf.h"
#include "timer.h"
#include "syscall.h"

static void serial_putc(char c) {
    __asm__ volatile ("outb %0, %1" : : "a"(c), "d"((unsigned short)0x3F8));
}
static void serial_puts(const char *s) {
    while (*s) serial_putc(*s++);
}

extern uint8_t user_prog_start[];
extern uint8_t user_prog_end[];

volatile uint64_t ticks = 0;
uint32_t g_magic = 0;
uint32_t g_mbi_addr = 0;

/* стеки для TSS */
static uint8_t tss_stack[16384] __attribute__((aligned(16)));
static uint8_t df_stack[16384]  __attribute__((aligned(16)));

static char linebuf[128];
static int linepos = 0;


static void task_a(void) {
    for (;;) {
        vga_puts("A");
        sleep_ms(100);
        
    }
}

static void task_b(void) {
    for (;;) {
        vga_puts("B");
        sleep_ms(100);
        
    }
}

static void irq_timer(interrupt_frame_t *f) {
    (void)f;
    ticks++;
    sched_tick();
}

static void irq_kbd(interrupt_frame_t *f) {
    (void)f;
    char c = kbd_getc();
    if (!c) return;

    if (c == '\n') {
        vga_putc('\n');
        linebuf[linepos] = 0;
        cmd_execute(linebuf);
        linepos = 0;
        vga_puts("> ");
        return;
    }
    if (c == '\b') {
        if (linepos > 0) {
            linepos--;
            vga_putc('\b'); vga_putc(' '); vga_putc('\b');
        }
        return;
    }
    if (linepos < (int)sizeof(linebuf) - 1) {
        linebuf[linepos++] = c;
        vga_putc(c);
    }
}

void kmain(uint32_t magic, uint32_t mbi_addr) {
    g_magic = magic;
    g_mbi_addr = mbi_addr;

    vga_init(magic, mbi_addr);
    vga_puts("zovKernel: kernel started\n");
    serial_puts("zovKernel: kernel started\n");

    idt_init();
    vga_puts("zovKernel: IDT initialized\n");
    serial_puts("zovKernel: IDT initialized\n");

    gdt_init();
    tss_set_rsp0((uint64_t)(tss_stack + sizeof(tss_stack)));
    tss_set_ist1((uint64_t)(df_stack + sizeof(df_stack)));
    vga_puts("zovKernel: GDT+TSS initialized\n");
    serial_puts("zovKernel: GDT+TSS initialized\n");

    syscall_init();   /* EFER.SCE + STAR/LSTAR/FMASK: без этого `syscall` в ring 3 даёт #UD */

    pic_init();
    pit_init(100);
    vga_puts("zovKernel: PIC+PIT initialized\n");
    serial_puts("zovKernel: PIC+PIT initialized\n");

    kbd_init();

    isr_register_handler(32, irq_timer);
    isr_register_handler(33, irq_kbd);

    pic_unmask(0);
    pic_unmask(1);

    pmm_init(magic, mbi_addr);
    vga_puts("zovKernel: PMM initialized\n");
    serial_puts("zovKernel: PMM initialized\n");

    vmm_init();
    vga_puts("zovKernel: VMM initialized\n");
    serial_puts("zovKernel: VMM initialized\n");

    heap_init();
    vga_puts("zovKernel: HEAP initialized\n");
    serial_puts("zovKernel: HEAP initialized\n");

    __asm__ volatile ("sti");
    vga_puts("zovKernel: interrupts enabled\n");
    serial_puts("zovKernel: interrupts enabled\n");

    vga_puts("> ");


    sched_init();
    sched_create(task_a);
    sched_create(task_b);

    uint64_t user_cr3 = vmm_create_address_space();
    if (user_cr3) {
        uint64_t old_cr3;
        __asm__ volatile ("mov %%cr3, %0" : "=r"(old_cr3));
        vmm_switch(user_cr3);

        uint64_t entry = elf_load_ex(user_prog_start,
                                     (uint64_t)(user_prog_end - user_prog_start),
                                     0, 1);
        if (entry) {
            void *usp_pa = pmm_alloc();
            uint64_t usp_va = 0x0000500000000000ULL;
            vmm_map(usp_va, (uint64_t)usp_pa, PAGE_RW | PAGE_USER);
            uint64_t usp_top = usp_va + PAGE_SIZE - 16;

            vmm_switch(old_cr3);

            sched_create_user((void (*)(void))entry, usp_top, user_cr3);
            vga_puts("ELF: user task created\n");
        } else {
            vmm_switch(old_cr3);
            vga_puts("ELF: load failed\n");
        }
    }


    


    sched_start();

    if (user_exited) {
        vga_puts("zovKernel: user program finished\n");
    } else {
        vga_puts("zovKernel: returned from user mode unexpectedly\n");
    }

    for (;;) __asm__ volatile ("cli; hlt");

    for (;;) __asm__ volatile ("hlt");
}
