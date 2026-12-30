#ifndef SYSCALL_H
#define SYSCALL_H

#include <stdint.h>

#define SYS_WRITE 1
#define SYS_EXIT  2

extern volatile int user_exited;

void syscall_init(void);
void enter_usermode(uint64_t rip, uint64_t rsp);

#endif
