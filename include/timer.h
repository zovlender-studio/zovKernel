#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>

/* ticks — глобальная переменная из kernel.c */
extern volatile uint64_t ticks;

void sleep_ms(uint64_t ms);
uint64_t uptime_ms(void);

#endif
