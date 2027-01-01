#include "vga.h"
#include "gfx.h"
#include "mb2.h"
#include <stdarg.h>

#define MAX_COLS 240
#define MAX_ROWS 100

static char cells[MAX_ROWS][MAX_COLS];
static uint32_t colors[MAX_ROWS][MAX_COLS];
static int cols = 80, rows = 25, scale = 1;
static int vga_row = 0, vga_col = 0;
static uint32_t fg = 0xAAAAAA;

static const uint32_t palette[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

static void put_cell(int y, int x, char c, uint32_t color) {
    if (cells[y][x] == c && colors[y][x] == color) return;
    cells[y][x] = c;
    colors[y][x] = color;
    gfx_draw_glyph(x * 8 * scale, y * 16 * scale, c, color, 0, scale);
}

static void cursor(int on) {
    int x = vga_col * 8 * scale, y = vga_row * 16 * scale;
    if (on) {
        gfx_fill_rect(x, y + 12 * scale, 8 * scale, 2 * scale, fg);
    } else {
        gfx_draw_glyph(x, y, cells[vga_row][vga_col],
                       colors[vga_row][vga_col], 0, scale);
    }
}

/* из framebuffer не читаем (это медленно): перерисовываем по теневому буферу */
static void newline(void) {
    vga_col = 0;
    if (++vga_row < rows) return;
    for (int y = 0; y < rows - 1; y++)
        for (int x = 0; x < cols; x++)
            put_cell(y, x, cells[y + 1][x], colors[y + 1][x]);
    for (int x = 0; x < cols; x++)
        put_cell(rows - 1, x, ' ', fg);
    vga_row = rows - 1;
}

void vga_init(uint32_t magic, uint32_t mbi_addr) {
    if (magic != MB2_MAGIC) return;
    const struct mb2_tag_fb *f = mb2_find(mbi_addr, MB2_TAG_FB);
    /* fb_type 1 = RGB; замаплены только первые 512 ГБ */
    if (!f || f->fb_type != 1 ||
        f->addr + (uint64_t)f->pitch * f->height > 0x8000000000ULL)
        return;
    gfx_init(f->addr, f->width, f->height, f->pitch, f->bpp);
    if (!gfx_is_ready()) return;
    scale = f->width >= 3200 ? 3 : f->width >= 1600 ? 2 : 1;
    cols = f->width / (8 * scale);
    rows = f->height / (16 * scale);
    if (cols > MAX_COLS) cols = MAX_COLS;
    if (rows > MAX_ROWS) rows = MAX_ROWS;
    vga_clear();
}

void vga_clear(void) {
    gfx_clear(0);
    for (int y = 0; y < rows; y++)
        for (int x = 0; x < cols; x++) {
            cells[y][x] = ' ';
            colors[y][x] = fg;
        }
    vga_row = 0;
    vga_col = 0;
    cursor(1);
}

void vga_set_color(uint8_t f, uint8_t bg) {
    (void)bg;
    fg = palette[f & 15];
}

static void put_char(char c) {
    if (c == '\n') { newline(); return; }
    if (c == '\r') { vga_col = 0; return; }
    if (c == '\b') {
        if (vga_col > 0) vga_col--;
        else if (vga_row > 0) { vga_row--; vga_col = cols - 1; }
        return;
    }
    if (c == '\t') {
        vga_col = (vga_col + 4) & ~3;
        if (vga_col >= cols) newline();
        return;
    }
    put_cell(vga_row, vga_col, c, fg);
    if (++vga_col >= cols) newline();
}

void vga_putc(char c) {
    cursor(0);
    put_char(c);
    cursor(1);
}

void vga_goto(int x, int y) {
    if (x < 0 || y < 0 || x >= cols || y >= rows) return;
    cursor(0);
    vga_col = x;
    vga_row = y;
    cursor(1);
}

uint32_t vga_size(void) {
    return (uint32_t)cols | (uint32_t)rows << 16;
}

void vga_puts(const char *s) {
    while (*s)
        vga_putc(*s++);
}

/* Простой printf: %s, %c, %d, %u, %x, %p, %% */
void vga_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    while (*fmt) {
        if (*fmt != '%') {
            vga_putc(*fmt++);
            continue;
        }
        fmt++;
        if (*fmt == '%') {
            vga_putc('%');
            fmt++;
            continue;
        }
        if (*fmt == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            vga_puts(s);
            fmt++;
            continue;
        }
        if (*fmt == 'c') {
            int c = va_arg(ap, int);
            vga_putc((char)c);
            fmt++;
            continue;
        }
        if (*fmt == 'd') {
            int v = va_arg(ap, int);
            char buf[16];
            int i = 0;
            unsigned int u;
            if (v < 0) {
                vga_putc('-');
                u = (unsigned int)(-v);
            } else {
                u = (unsigned int)v;
            }
            if (u == 0) buf[i++] = '0';
            while (u) { buf[i++] = (char)('0' + u % 10); u /= 10; }
            while (i--) vga_putc(buf[i]);
            fmt++;
            continue;
        }
        if (*fmt == 'u') {
            unsigned int u = va_arg(ap, unsigned int);
            char buf[16];
            int i = 0;
            if (u == 0) buf[i++] = '0';
            while (u) { buf[i++] = (char)('0' + u % 10); u /= 10; }
            while (i--) vga_putc(buf[i]);
            fmt++;
            continue;
        }
        if (*fmt == 'x' || *fmt == 'p') {
            unsigned long u = (*fmt == 'p')
                ? (unsigned long)va_arg(ap, void *)
                : va_arg(ap, unsigned int);
            const char *hex = "0123456789abcdef";
            char buf[32];
            int i = 0;
            if (u == 0) buf[i++] = '0';
            while (u) { buf[i++] = hex[u & 0xF]; u >>= 4; }
            if (*fmt == 'p') vga_puts("0x");
            while (i--) vga_putc(buf[i]);
            fmt++;
            continue;
        }
        /* неизвестный спецификатор — просто печатаем */
        vga_putc('%');
        vga_putc(*fmt);
        fmt++;
    }
    va_end(ap);
}

void vga_set_theme(int theme) {
    fg = palette[theme == 1 ? VGA_LIGHT_GREEN : theme == 2 ? VGA_YELLOW : VGA_LIGHT_GREY];
}
