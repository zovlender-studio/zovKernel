#include "timer.h"
#include "pic.h"

/* 100 Гц PIT → 1 тик = 10 мс */
#define TICKS_PER_MS 100

void sleep_ms(uint64_t ms) {
    uint64_t target = ticks + ms * TICKS_PER_MS / 1000;
    while (ticks < target) {
        __asm__ volatile ("sti; hlt");
    }
}

uint64_t uptime_ms(void) {
    return ticks * 10;
}
