#ifndef CMD_H
#define CMD_H

#include <stdint.h>

void cmd_execute(const char *line);
void cmd_poweroff(void);
void cmd_reboot(void);

#endif
