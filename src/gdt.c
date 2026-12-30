#include "gdt.h"
#include <stddef.h>

/* 7 записей: null, kcode, kdata, ucode, udata, tss_low, tss_high */
static uint64_t gdt[7];
static struct tss_entry tss;
static struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) gdtp;

void gdt_init(void) {
    /* обнулить TSS */
    uint8_t *p = (uint8_t *)&tss;
    for (size_t i = 0; i < sizeof(tss); i++) p[i] = 0;
    tss.iomap_base = sizeof(tss);

    /* 0: null */
    gdt[0] = 0;

    /* 1: kernel code 64-bit, селектор 0x08 */
    gdt[1] = 0x00209A0000000000ULL;
    /* 2: kernel data, селектор 0x10 */
    gdt[2] = 0x0000920000000000ULL;

    /* 3: user code 64-bit, селектор 0x18 (DPL=3) */
    gdt[3] = 0x0020FA0000000000ULL;
    /* 4: user data, селектор 0x20 (DPL=3) */
    gdt[4] = 0x0000F20000000000ULL;

    /* 5-6: TSS (16 байт), селектор 0x28 */
    uint64_t base = (uint64_t)&tss;
    uint32_t limit = sizeof(tss) - 1;

    gdt[5] = ((uint64_t)(limit & 0xFFFF)) |
             ((uint64_t)(base & 0xFFFFFF) << 16) |
             ((uint64_t)0x89 << 40) |
             ((uint64_t)((limit >> 16) & 0xF) << 48) |
             ((uint64_t)((base >> 24) & 0xFF) << 56);

    gdt[6] = (base >> 32) & 0xFFFFFFFF;

    gdtp.limit = sizeof(gdt) - 1;
    gdtp.base  = (uint64_t)&gdt;

    __asm__ volatile ("lgdt %0" : : "m"(gdtp));

    /* перезагрузить сегменты и CS через lretq */
    __asm__ volatile (
        "mov $0x10, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        "mov %%ax, %%ss\n"
        "pushq $0x08\n"
        "lea 1f(%%rip), %%rax\n"
        "pushq %%rax\n"
        "lretq\n"
        "1:\n"
        : : : "rax", "memory"
    );

    /* загрузить TSS */
    __asm__ volatile ("ltr %%ax" : : "a"((uint16_t)0x28));
}

void tss_set_rsp0(uint64_t rsp0) {
    tss.rsp0 = rsp0;
}

void tss_set_ist1(uint64_t ist1) {
    tss.ist1 = ist1;
}
