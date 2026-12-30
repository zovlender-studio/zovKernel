# zovOS — шаг 1: IDT + обработчики исключений

Файлы: include/idt.h, src/idt.c, src/isr.asm, Makefile.

## Подключение в kmain
    #include "idt.h"
    idt_init();                 // после загрузки GDT
    // если есть TSS: tss.ist1 = idt_df_stack_top(); ltr уже выполнен
    // если TSS ещё нет: собирай с -DIDT_DF_IST=0
    idt_selftest(0);            // 0=#DE 1=#BP 2=#UD 3=#PF 4=#GP

## Сборка
    make CC=x86_64-elf-gcc
    # добавь build/idt.o build/isr.o в линковку ядра

## Проверка в QEMU
    qemu-system-x86_64 -cdrom zovos.iso -serial stdio -no-reboot -no-shutdown -d int,cpu_reset

Ожидаемо: в serial баннер "*** KERNEL EXCEPTION ***", имя вектора, дамп регистров;
для #PF ещё CR2 и причина. #BP логируется и выполнение продолжается.

## Заметки
- Вывод идёт напрямую в COM1 (0x3F8), без зависимости от твоих заголовков.
- pic_send_eoi объявлена weak: шаг 2 (PIC) определит её, EOI пойдёт автоматически.
- KERNEL_CS по умолчанию 0x08, переопредели через -DKERNEL_CS=...
