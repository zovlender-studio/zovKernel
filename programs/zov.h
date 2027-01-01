/* маленькая библиотека для программ zovKernel; подключается один раз */
#ifndef ZOV_H
#define ZOV_H

static inline long zov_syscall(long n, long a, long b, long c) {
    long r;
    __asm__ volatile ("syscall"
        : "=a"(r), "+D"(a), "+S"(b), "+d"(c)
        : "0"(n)
        : "rcx", "r8", "r9", "r10", "r11", "memory");
    return r;
}

static inline long zov_len(const char *s) { long n = 0; while (s[n]) n++; return n; }
static inline void zov_print(const char *s) { zov_syscall(1, 1, (long)s, zov_len(s)); }
static inline void zov_exit(void) { zov_syscall(2, 0, 0, 0); for (;;) __asm__ volatile ("pause"); }
static inline char zov_getkey(void) { return (char)zov_syscall(3, 0, 0, 0); }
static inline long zov_ticks(void) { return zov_syscall(4, 0, 0, 0); }
static inline void zov_clear(void) { zov_syscall(5, 0, 0, 0); }
static inline void zov_goto(int x, int y) { zov_syscall(6, x, y, 0); }
static inline void zov_screen(int *w, int *h) {
    long s = zov_syscall(7, 0, 0, 0);
    *w = s & 0xFFFF;
    *h = s >> 16;
}
static inline long zov_read(const char *name, void *buf, long max) {
    return zov_syscall(8, (long)name, (long)buf, max);
}
static inline long zov_write(const char *name, const void *buf, long len) {
    return zov_syscall(9, (long)name, (long)buf, len);
}

int main(void);
__attribute__((section(".text.start"), used)) void _start(void) {
    main();
    zov_exit();
}
#endif
