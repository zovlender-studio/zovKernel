
zovKernel — Step 1: IDT & Exception Handlers

Files: include/idt.h, src/idt.c, src/isr.asm, Makefile.

Integration in kmain

c
#include "idt.h"

idt_init();          // call after loading the GDT
// If a TSS is configured: tss.ist1 = idt_df_stack_top(); (with ltr already loaded)
// If there is no TSS yet: build with -DIDT_DF_IST=0
idt_selftest(0);     // 0 = #DE, 1 = #BP, 2 = #UD, 3 = #PF, 4 = #GP

Build

sh
make CC=x86_64-elf-gcc
# Link build/idt.o and build/isr.o into the kernel image

Testing in QEMU

sh
qemu-system-x86_64 -cdrom zovos.iso -serial stdio -no-reboot -no-shutdown -d int,cpu_reset

Expected serial output: the "*** KERNEL EXCEPTION ***" banner, vector name, and register dump (plus CR2 and fault reason for #PF). #BP logs the state and resumes execution.

Notes

• Output writes directly to COM1 (0x3F8) with no dependency on your project headers.
• pic_send_eoi is declared as a weak symbol: once Step 2 (PIC) defines it, EOIs are sent automatically.
• KERNEL_CS defaults to 0x08 and can be overridden with -DKERNEL_CS=....
