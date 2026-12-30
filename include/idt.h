#ifndef ZOVOS_IDT_H
#define ZOVOS_IDT_H

#include <stdint.h>

#ifndef KERNEL_CS
#define KERNEL_CS 0x08          /* селектор кода ядра из твоей GDT */
#endif

/* IST-слот для #DF (1..7). 0 = без отдельного стека (если TSS ещё нет). */
#ifndef IDT_DF_IST
#define IDT_DF_IST 1
#endif

#define IDT_ENTRIES   256
#define IRQ_BASE      32        /* вектор IRQ0 после ремапа PIC */

/* Порядок полей = порядок на стеке после isr_common (от младшего адреса). */
typedef struct interrupt_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector;
    uint64_t error_code;        /* 0, если у вектора нет кода ошибки */
    /* Пушится процессором */
    uint64_t rip, cs, rflags, rsp, ss;
} interrupt_frame_t;

typedef void (*isr_handler_fn)(interrupt_frame_t *frame);

void idt_init(void);
void idt_set_gate(uint8_t vector, void *handler, uint8_t ist, uint8_t type_attr);

/* Регистрация C-обработчика на вектор (для IRQ и т.п.). */
void isr_register_handler(uint8_t vector, isr_handler_fn fn);

/* Вершина стека для #DF: запиши в tss.ist1 (или нужный слот). */
uint64_t idt_df_stack_top(void);

/* Вызывается из isr_common (isr.asm). */
void isr_handler(interrupt_frame_t *frame);

/* Провокация исключений для проверки: 0=#DE 1=#BP 2=#UD 3=#PF 4=#GP */
void idt_selftest(int which);

#endif
