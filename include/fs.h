#ifndef FS_H
#define FS_H

void fs_mkfs(void);
void fs_ls(void);
void fs_cat(const char *name);
void fs_write(const char *args);    /* "имя текст" */

#endif
