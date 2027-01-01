#ifndef SYSCALL_H
#define SYSCALL_H

#include <stdint.h>

#define SYS_WRITE 1
#define SYS_EXIT  2
#define SYS_GETKEY    3     /* () -> символ или 0, не ждёт */
#define SYS_TICKS     4     /* () -> тики по 10 мс */
#define SYS_CLEAR     5
#define SYS_GOTO      6     /* (x, y) */
#define SYS_SCREEN    7     /* () -> столбцы | строки << 16 */
#define SYS_READFILE  8     /* (имя, буфер, макс) -> размер или -1 */
#define SYS_WRITEFILE 9     /* (имя, буфер, размер) -> 0 или -1 */

extern volatile int user_exited;

void syscall_init(void);
void enter_usermode(uint64_t rip, uint64_t rsp);

#endif
