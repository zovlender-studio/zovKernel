#ifndef KBD_H
#define KBD_H

#include <stdint.h>

void kbd_init(void);
void kbd_irq(void);
char kbd_getc(void);
void kbd_flush(void);

#endif
