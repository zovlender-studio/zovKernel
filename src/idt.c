#include <stdint.h>
#include <stddef.h>
#include "idt.h"

/* ---------- IDT ---------- */

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;           /* биты 0..2 */
    uint8_t  type_attr;     /* P | DPL | 0 | type */
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} idt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} idtr_t;

#define GATE_INTERRUPT 0x8E     /* P=1, DPL=0, interrupt gate (IF сбрасывается) */

static idt_entry_t idt[IDT_ENTRIES] __attribute__((aligned(16)));
static isr_handler_fn handlers[IDT_ENTRIES];

extern void *isr_stub_table[];  /* 48 адресов из isr.asm */

/* ---------- стек для #DF ---------- */

#define DF_STACK_SIZE (4096 * 4)
static uint8_t df_stack[DF_STACK_SIZE] __attribute__((aligned(16)));

uint64_t idt_df_stack_top(void)
{
    return (uint64_t)(df_stack + DF_STACK_SIZE);
}

/* ---------- COM1 (независимый вывод) ---------- */

#define COM1 0x3F8

static inline void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile ("outb %0, %1" : : "a"(v), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void com1_init(void)
{
    outb(COM1 + 1, 0x00);   /* без прерываний */
    outb(COM1 + 3, 0x80);   /* DLAB */
    outb(COM1 + 0, 0x01);   /* 115200 */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);   /* 8N1 */
    outb(COM1 + 2, 0xC7);   /* FIFO */
    outb(COM1 + 4, 0x0B);
}

static void com1_putc(char c)
{
    while ((inb(COM1 + 5) & 0x20) == 0) { }
    outb(COM1, (uint8_t)c);
}

static void puts_(const char *s)
{
    while (*s) {
        if (*s == '\n') com1_putc('\r');
        com1_putc(*s++);
    }
}

static void put_hex(uint64_t v)
{
    static const char d[] = "0123456789abcdef";
    puts_("0x");
    for (int i = 60; i >= 0; i -= 4)
        com1_putc(d[(v >> i) & 0xF]);
}

static void put_reg(const char *name, uint64_t v)
{
    puts_(name);
    puts_("=");
    put_hex(v);
}

/* ---------- имена исключений ---------- */

static const char *const exception_names[32] = {
    "#DE Divide Error",
    "#DB Debug",
    "NMI",
    "#BP Breakpoint",
    "#OF Overflow",
    "#BR Bound Range Exceeded",
    "#UD Invalid Opcode",
    "#NM Device Not Available",
    "#DF Double Fault",
    "Coprocessor Segment Overrun",
    "#TS Invalid TSS",
    "#NP Segment Not Present",
    "#SS Stack-Segment Fault",
    "#GP General Protection",
    "#PF Page Fault",
    "Reserved",
    "#MF x87 Floating-Point",
    "#AC Alignment Check",
    "#MC Machine Check",
    "#XM SIMD Floating-Point",
    "#VE Virtualization",
    "#CP Control Protection",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
    "#HV Hypervisor Injection",
    "#VC VMM Communication",
    "#SX Security Exception",
    "Reserved",
};

static inline uint64_t read_cr2(void)
{
    uint64_t v;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(v));
    return v;
}

static inline uint64_t read_cr3(void)
{
    uint64_t v;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(v));
    return v;
}

static void dump_frame(const interrupt_frame_t *f)
{
    put_reg("RAX", f->rax); puts_("  "); put_reg("RBX", f->rbx); puts_("\n");
    put_reg("RCX", f->rcx); puts_("  "); put_reg("RDX", f->rdx); puts_("\n");
    put_reg("RSI", f->rsi); puts_("  "); put_reg("RDI", f->rdi); puts_("\n");
    put_reg("RBP", f->rbp); puts_("  "); put_reg("RSP", f->rsp); puts_("\n");
    put_reg("R8 ", f->r8);  puts_("  "); put_reg("R9 ", f->r9);  puts_("\n");
    put_reg("R10", f->r10); puts_("  "); put_reg("R11", f->r11); puts_("\n");
    put_reg("R12", f->r12); puts_("  "); put_reg("R13", f->r13); puts_("\n");
    put_reg("R14", f->r14); puts_("  "); put_reg("R15", f->r15); puts_("\n");
    put_reg("RIP", f->rip); puts_("  "); put_reg("RFL", f->rflags); puts_("\n");
    put_reg("CS ", f->cs);  puts_("  "); put_reg("SS ", f->ss);  puts_("\n");
    put_reg("CR3", read_cr3()); puts_("\n");
}

static void page_fault_info(uint64_t err)
{
    puts_("  CR2 (fault addr) = ");
    put_hex(read_cr2());
    puts_("\n  cause: ");
    puts_((err & 1)  ? "protection violation" : "page not present");
    puts_((err & 2)  ? ", write"              : ", read");
    puts_((err & 4)  ? ", user"               : ", supervisor");
    if (err & 8)  puts_(", reserved bit set");
    if (err & 16) puts_(", instruction fetch");
    puts_("\n");
}

static void __attribute__((noreturn)) halt_forever(void)
{
    for (;;)
        __asm__ volatile ("cli; hlt");
}

static void __attribute__((noreturn)) fatal_exception(const interrupt_frame_t *f)
{
    uint64_t v = f->vector;

    puts_("\n*** KERNEL EXCEPTION ***\n");
    puts_("  vector ");
    put_hex(v);
    puts_(": ");
    puts_(v < 32 ? exception_names[v] : "Unknown");
    puts_("\n  error code = ");
    put_hex(f->error_code);
    puts_("\n");

    if (v == 14)
        page_fault_info(f->error_code);

    dump_frame(f);
    puts_("System halted.\n");
    halt_forever();
}

/* ---------- публичный API ---------- */

void idt_set_gate(uint8_t vector, void *handler, uint8_t ist, uint8_t type_attr)
{
    uint64_t addr = (uint64_t)handler;
    idt[vector].offset_low  = (uint16_t)(addr & 0xFFFF);
    idt[vector].selector    = KERNEL_CS;
    idt[vector].ist         = ist & 0x7;
    idt[vector].type_attr   = type_attr;
    idt[vector].offset_mid  = (uint16_t)((addr >> 16) & 0xFFFF);
    idt[vector].offset_high = (uint32_t)(addr >> 32);
    idt[vector].zero        = 0;
}

void isr_register_handler(uint8_t vector, isr_handler_fn fn)
{
    handlers[vector] = fn;
}

void idt_init(void)
{
    com1_init();

    for (size_t i = 0; i < IDT_ENTRIES; i++)
        idt[i] = (idt_entry_t){0};

    for (int v = 0; v < 48; v++) {
        uint8_t ist = (v == 8) ? IDT_DF_IST : 0;
        idt_set_gate((uint8_t)v, isr_stub_table[v], ist, GATE_INTERRUPT);
    }

    idtr_t idtr = {
        .limit = (uint16_t)(sizeof(idt) - 1),
        .base  = (uint64_t)&idt[0],
    };
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}

/* PIC-модуль (шаг 2) определит эту функцию; пока она weak и может быть NULL. */
extern void pic_send_eoi(uint8_t irq) __attribute__((weak));

void isr_handler(interrupt_frame_t *f)
{
    uint64_t v = f->vector;

    if (handlers[v]) {
        /* Зарегистрированный обработчик имеет приоритет (IRQ и любые другие). */
        handlers[v](f);
    } else if (v == 3) {
        /* #BP не фатален: логируем и продолжаем. */
        puts_("[#BP] int3 at rip=");
        put_hex(f->rip);
        puts_("\n");
    } else if (v < 32) {
        fatal_exception(f);
    }
    /* IRQ без обработчика молча игнорируются, но EOI всё равно нужен. */

    if (v >= IRQ_BASE && v < IRQ_BASE + 16 && pic_send_eoi)
        pic_send_eoi((uint8_t)(v - IRQ_BASE));
}

/* ---------- самотест ---------- */

void idt_selftest(int which)
{
    switch (which) {
    case 0: {                               /* #DE */
        volatile int zero = 0;
        volatile int x = 1 / zero;
        (void)x;
        break;
    }
    case 1:                                 /* #BP */
        __asm__ volatile ("int3");
        break;
    case 2:                                 /* #UD */
        __asm__ volatile ("ud2");
        break;
    case 3: {                               /* #PF (канонический, но не отображён) */
        volatile uint64_t *p = (volatile uint64_t *)0x0000600000000000ULL;
        *p = 1;
        break;
    }
    case 4:                                 /* #GP (невалидный селектор) */
        __asm__ volatile ("mov $0x1234, %%ax; mov %%ax, %%ds" : : : "ax");
        break;
    default:
        break;
    }
}
