#include "cmd.h"
#include "vga.h"
#include "pic.h"
#include "pmm.h"
#include "cpu.h"
#include "io.h"
#include "kbd.h"
#include "idt.h"
#include "sched.h"
#include "pci.h"
#include "ahci.h"
#include "fs.h"
#include "run.h"

extern volatile uint64_t ticks;
extern uint32_t g_magic;
extern uint32_t g_mbi_addr;

static int str_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == *b;
}

static int starts_with(const char *s, const char *prefix) {
    while (*prefix) {
        if (*s != *prefix) return 0;
        s++; prefix++;
    }
    return 1;
}

static void cmd_help(void) {
    vga_puts("Commands:\n");
    vga_puts("  help          - this message\n");
    vga_puts("  user-exit     - stop the user program\n");
    vga_puts("  lspci         - list PCI devices\n");
    vga_puts("  disk          - list SATA disks\n");
    vga_puts("  mkfs, ls      - format blank disk, list files\n");
    vga_puts("  write F TEXT  - write a file\n");
    vga_puts("  cat F         - print a file\n");
    vga_puts("  rm F          - delete a file\n");
    vga_puts("  run F         - run a program\n");
    vga_puts("  info          - kernel/system info\n");
    vga_puts("  hw            - refresh/print hardware info\n");
    vga_puts("  cpu           - CPU vendor and features\n");
    vga_puts("  mem           - physical memory map\n");
    vga_puts("  uptime        - time since boot\n");
    vga_puts("  echo <text>   - echo text\n");
    vga_puts("  testalloc [N] - allocate N pages (default 3)\n");
    vga_puts("  crash [0..4]  - trigger exception: 0=#DE 1=#BP 2=#UD 3=#PF 4=#GP\n");
    vga_puts("  vga [default|green|amber] - console theme\n");
    vga_puts("  sleep         - halt CPU until interrupt\n");
    vga_puts("  reboot        - reboot machine\n");
    vga_puts("  poweroff      - power off machine\n");
    vga_puts("  clear         - clear screen\n");
}

static void cmd_info(void) {
    vga_printf("zovKernel system info\n");
    vga_printf("  ticks: %u\n", (unsigned int)ticks);
    vga_printf("  PMM: total=%u pages, free=%u pages\n",
               (unsigned int)pmm_total_pages(),
               (unsigned int)pmm_free_pages());
}

static void cmd_hw(void) {
    vga_puts("Refreshing hardware info...\n");
    kbd_init();
    cpu_print_info();
    vga_printf("PIC: master mask=0x%x slave mask=0x%x\n",
               inb(0x21), inb(0xA1));
    vga_printf("PIT ticks: %u\n", (unsigned int)ticks);
}

void cmd_poweroff(void) {
    vga_puts("Power off...\n");
    outb(0x604, 0x00);
    outb(0x604, 0x20);
    outb(0x501, 0x00);
    for (;;) __asm__ volatile ("cli; hlt");
}

void cmd_reboot(void) {
    vga_puts("Rebooting...\n");
    outb(0x64, 0xFE);
    for (;;) __asm__ volatile ("cli; hlt");
}

static void cmd_sleep(void) {
    vga_puts("Sleeping (waiting for interrupt)...\n");
    __asm__ volatile ("sti");
    for (;;) {
        __asm__ volatile ("hlt");
        if (kbd_getc()) {
            vga_puts("Awake!\n");
            return;
        }
    }
}

static void cmd_clear(void) {
    vga_clear();
}

static void cmd_echo(const char *rest) {
    while (*rest == ' ') rest++;
    vga_puts(rest);
    vga_putc('\n');
}

static void cmd_uptime(void) {
    vga_printf("uptime: %u ticks (%u.%u s)\n",
               (unsigned int)ticks,
               (unsigned int)(ticks / 100),
               (unsigned int)(ticks % 100));
}

static void cmd_testalloc(const char *rest) {
    while (*rest == ' ') rest++;
    int n = 0;
    if (*rest) {
        while (*rest >= '0' && *rest <= '9') {
            n = n * 10 + (*rest - '0');
            rest++;
        }
    }
    if (n <= 0) n = 3;
    if (n > 32) n = 32;
    vga_printf("Allocating %u pages...\n", (unsigned int)n);
    for (int i = 0; i < n; i++) {
        void *p = pmm_alloc();
        if (!p) {
            vga_puts("  out of memory\n");
            break;
        }
        vga_printf("  [%u] %p\n", (unsigned int)i, p);
    }
    vga_printf("PMM free: %u pages\n", (unsigned int)pmm_free_pages());
}

static void cmd_crash(const char *rest) {
    while (*rest == ' ') rest++;
    int v = 0;
    if (*rest >= '0' && *rest <= '9')
        v = *rest - '0';
    vga_printf("Triggering exception %u...\n", (unsigned int)v);
    idt_selftest(v);
    vga_puts("Returned (exception was handled or not triggered)\n");
}

static void cmd_vga(const char *rest) {
    while (*rest == ' ') rest++;
    if (starts_with(rest, "green")) {
        vga_set_theme(1);
        vga_puts("VGA theme: green\n");
    } else if (starts_with(rest, "amber")) {
        vga_set_theme(2);
        vga_puts("VGA theme: amber\n");
    } else {
        vga_set_theme(0);
        vga_puts("VGA theme: default\n");
    }
}

void cmd_execute(const char *line) {
    while (*line == ' ') line++;
    if (*line == 0) return;

    if (str_eq(line, "help")) { cmd_help(); return; }
    if (str_eq(line, "info")) { cmd_info(); return; }
    if (str_eq(line, "hw")) { cmd_hw(); return; }
    if (str_eq(line, "cpu")) { cpu_print_info(); return; }
    if (str_eq(line, "mem")) { pmm_print_map(g_magic, g_mbi_addr); return; }
    if (str_eq(line, "uptime")) { cmd_uptime(); return; }
    if (str_eq(line, "sleep")) { cmd_sleep(); return; }
    if (str_eq(line, "reboot")) { cmd_reboot(); return; }
    if (str_eq(line, "poweroff")) { cmd_poweroff(); return; }
    if (str_eq(line, "clear")) { cmd_clear(); return; }
    if (str_eq(line, "mkfs")) { fs_mkfs(); return; }
    if (str_eq(line, "ls")) { fs_ls(); return; }
    if (line[0] == 'c' && line[1] == 'a' && line[2] == 't' && line[3] == ' ') {
        fs_cat(line + 4);
        return;
    }
    if (line[0] == 'w' && line[1] == 'r' && line[2] == 'i' && line[3] == 't' &&
        line[4] == 'e' && line[5] == ' ') {
        fs_write(line + 6);
        return;
    }
    if (line[0] == 'r' && line[1] == 'm' && line[2] == ' ') {
        fs_rm(line + 3);
        return;
    }
    if (line[0] == 'r' && line[1] == 'u' && line[2] == 'n' && line[3] == ' ') {
        run_program(line + 4);
        return;
    }
    if (str_eq(line, "disk")) { ahci_info(); return; }
    if (str_eq(line, "lspci")) { pci_list(); return; }
    if (str_eq(line, "user-exit")) {
        vga_puts(sched_kill_user() ? "[user exited]\n" : "no user program running\n");
        return;
    }

    if (starts_with(line, "echo ")) { cmd_echo(line + 5); return; }
    if (starts_with(line, "testalloc")) { cmd_testalloc(line + 9); return; }
    if (starts_with(line, "crash")) { cmd_crash(line + 5); return; }
    if (starts_with(line, "vga")) { cmd_vga(line + 3); return; }

    vga_printf("Unknown command: %s\n", line);
}
