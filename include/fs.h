#ifndef FS_H
#define FS_H
#include <stdint.h>

#define FS_MAX_FILE (12 * 4096)

void fs_mkfs(void);
void fs_ls(void);
void fs_cat(const char *name);
void fs_rm(const char *name);
int  fs_read(const char *name, uint8_t *buf, uint32_t max);   /* размер или -1 */
void fs_write(const char *args);    /* "имя текст" */

#endif
