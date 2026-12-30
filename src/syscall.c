#include "sched.h"
#include "syscall.h"
#include "vga.h"
#include "pmm.h"
#include "vmm.h"
#include "heap.h"

extern void syscall_entry(void);

uint8_t syscall_stack[16384] __attribute__((aligned(16)));
uint64_t syscall_stack_top = 0;
volatile int user_exited = 0;

static inline void wrmsr(uint32_t msr, uint64_t val) {
    uint32_t lo = (uint32_t)val;
    uint32_t hi = (uint32_t)(val >> 32);
    __asm__ volatile ("wrmsr" : : "c"(msr), "a"(lo), "d"(hi));
}

static inline uint64_t rdmsr(uint32_t msr) {
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

void syscall_init(void) {
    syscall_stack_top = (uint64_t)(syscall_stack + sizeof(syscall_stack));

    uint64_t efer = rdmsr(0xC0000080);
    efer |= 1; /* SCE */
    wrmsr(0xC0000080, efer);

    /* STAR: kernel CS=0x08, user base=0x10 (user CS=0x18+3, user SS=0x20+3) */
    uint64_t star = ((uint64_t)0x08 << 32) | ((uint64_t)0x10 << 48);
    wrmsr(0xC0000081, star);

    wrmsr(0xC0000082, (uint64_t)syscall_entry); /* LSTAR */
    wrmsr(0xC0000084, 0x200 | 0x400);           /* FMASK: IF + DF */

    vga_puts("SYSCALL: initialized\n");
}

uint64_t syscall_handler(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3) {
    switch (num) {
    case SYS_WRITE: {
        const char *s = (const char *)a2;
        for (uint64_t i = 0; i < a3; i++) {
            vga_putc(s[i]);
            __asm__ volatile ("outb %0, %1" : : "a"(s[i]), "d"((unsigned short)0x3F8));
        }
        return a3;
    }
    case SYS_EXIT:
        vga_puts("\n[user exited]\n");
        user_exited = 1;
        sched_exit();
        return 0;
    default:
        vga_printf("SYSCALL: unknown %u\n", (unsigned int)num);
        return (uint64_t)-1;
    }
}

/* Переход в ring 3 через iretq */
void enter_usermode(uint64_t rip, uint64_t rsp) {
    uint64_t user_cs = 0x1B; /* 0x18 | 3 */
    uint64_t user_ss = 0x23; /* 0x20 | 3 */
    uint64_t rflags  = 0x202;

    __asm__ volatile (
        "cli\n"
        "mov $0x23, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        "pushq %[ss]\n"
        "pushq %[rsp]\n"
        "pushq %[rflags]\n"
        "pushq %[cs]\n"
        "pushq %[rip]\n"
        "iretq\n"
        :
        : [ss]"r"(user_ss), [rsp]"r"(rsp), [rflags]"r"(rflags),
          [cs]"r"(user_cs), [rip]"r"(rip)
        : "rax", "memory"
    );
}
