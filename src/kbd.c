#include "kbd.h"
#include "sched.h"
#include "vga.h"

#define KBD_DATA 0x60
#define KBD_STAT 0x64

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* US-раскладка, только make-коды */
static const char kbd_us[128] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',
    0,'*',0,' ',
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
};

void kbd_init(void) {
    /* просто сбросить буфер */
    while (inb(KBD_STAT) & 0x01)
        (void)inb(KBD_DATA);
}

/* кольцевой буфер: пишет только IRQ, читает только задача */
#define KBD_BUF 128
static volatile char buf[KBD_BUF];
static volatile unsigned head = 0, tail = 0;

void kbd_irq(void) {
    if (!(inb(KBD_STAT) & 0x01))
        return;
    uint8_t sc = inb(KBD_DATA);
    if (sc & 0x80)
        return; /* release */
    if (sc == 0x01) {               /* Esc */
        if (sched_kill_user())
            vga_puts("\n[user exited]\n");
        return;
    }
    char c = kbd_us[sc & 0x7F];
    if (c && head - tail < KBD_BUF) {
        buf[head % KBD_BUF] = c;
        head++;
    }
}

void kbd_flush(void) {
    tail = head;
}

char kbd_getc(void) {
    if (head == tail)
        return 0;
    char c = buf[tail % KBD_BUF];
    tail++;
    return c;
}
