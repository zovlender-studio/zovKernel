#ifndef GFX_H
#define GFX_H

#include <stdint.h>

#define GFX_COLOR_BLACK   0x000000
#define GFX_COLOR_WHITE   0xFFFFFF
#define GFX_COLOR_RED     0xFF0000
#define GFX_COLOR_GREEN   0x00FF00
#define GFX_COLOR_BLUE    0x0000FF
#define GFX_COLOR_GREY    0xAAAAAA
#define GFX_COLOR_YELLOW  0xFFFF00
#define GFX_COLOR_CYAN    0x00FFFF

void gfx_init(uint64_t addr, uint32_t width, uint32_t height,
              uint32_t pitch, uint8_t bpp);
int  gfx_is_ready(void);
void gfx_clear(uint32_t color);
void gfx_pixel(int x, int y, uint32_t color);
void gfx_fill_rect(int x, int y, int w, int h, uint32_t color);
void gfx_draw_glyph(int x, int y, char c, uint32_t fg, uint32_t bg, int scale);
uint32_t gfx_width(void);
uint32_t gfx_height(void);

#endif
