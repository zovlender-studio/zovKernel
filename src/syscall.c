#include "sched.h"
#include "syscall.h"
#include "vga.h"
#include "pmm.h"
#include "vmm.h"
#include "heap.h"
#include "kbd.h"
#include "timer.h"
#include "fs.h"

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

/* программа может передавать только свои страницы, иначе читала бы память ядра */
static int user_ok(uint64_t addr, uint64_t len) {
    if (addr >= 0x0000800000000000ULL || len > 0x100000) return 0;
    if (!len) return 1;
    uint64_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    for (uint64_t p = addr & ~0xFFFULL; p < addr + len; p += 4096) {
        uint64_t entry = cr3;
        for (int shift = 39; shift >= 12; shift -= 9) {
            const uint64_t *t = (const uint64_t *)(entry & 0x000FFFFFFFFFF000ULL);
            entry = t[(p >> shift) & 0x1FF];
            if ((entry & 5) != 5) return 0;                     /* present + user */
            if (shift > 12 && (entry & 0x80)) return 0;
        }
    }
    return 1;
}

static int user_name(uint64_t addr, char *out) {
    for (int i = 0; i < 60; i++) {
        if (!user_ok(addr + i, 1)) return 0;
        out[i] = *(const char *)(addr + i);
        if (!out[i]) return i > 0;
    }
    return 0;
}

uint64_t syscall_handler(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3) {
    switch (num) {
    case SYS_WRITE: {
        const char *s = (const char *)a2;
        if (!user_ok(a2, a3)) return (uint64_t)-1;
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
    case SYS_GETKEY:
        return (unsigned char)kbd_getc();
    case SYS_TICKS:
        return ticks;
    case SYS_CLEAR:
        vga_clear();
        return 0;
    case SYS_GOTO:
        vga_goto((int)a1, (int)a2);
        return 0;
    case SYS_SCREEN:
        return vga_size();
    case SYS_READFILE: {
        char name[60];
        if (!user_name(a1, name) || !user_ok(a2, a3)) return (uint64_t)-1;
        return (uint64_t)(int64_t)fs_read(name, (uint8_t *)a2, (uint32_t)a3);
    }
    case SYS_WRITEFILE: {
        char name[60];
        if (!user_name(a1, name) || a3 > FS_MAX_FILE || !user_ok(a2, a3))
            return (uint64_t)-1;
        return fs_save(name, (const uint8_t *)a2, (uint32_t)a3) ? 0 : (uint64_t)-1;
    }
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
