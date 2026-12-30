#include "cpu.h"
#include "vga.h"

static inline void cpuid(uint32_t leaf, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d) {
    __asm__ volatile ("cpuid"
        : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
        : "a"(leaf), "c"(0));
}

void cpu_print_info(void) {
    uint32_t a, b, c, d;
    char vendor[13];
    cpuid(0, &a, &b, &c, &d);
    *(uint32_t *)&vendor[0] = b;
    *(uint32_t *)&vendor[4] = d;
    *(uint32_t *)&vendor[8] = c;
    vendor[12] = 0;

    vga_printf("CPU vendor: %s\n", vendor);

    cpuid(1, &a, &b, &c, &d);
    vga_printf("CPU family/model/stepping: %u.%u.%u\n",
               (unsigned int)((a >> 8) & 0xF),
               (unsigned int)((a >> 4) & 0xF),
               (unsigned int)(a & 0xF));

    vga_printf("CPU features: SSE=%u SSE2=%u SSE3=%u AVX=%u\n",
               (unsigned int)((d >> 25) & 1),
               (unsigned int)((d >> 26) & 1),
               (unsigned int)((c >> 0) & 1),
               (unsigned int)((c >> 28) & 1));
}
