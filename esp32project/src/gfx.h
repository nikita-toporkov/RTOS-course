#pragma once
// 1-bpp framebuffer in SSD1306 native layout: page[y>>3][x], bit (y&7), LSB on top.
// Pure C: no FreeRTOS / ESP-IDF includes, so render.c and host tests can use it.

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"

typedef struct {
    uint8_t page[OLED_PAGES][OLED_WIDTH];
} gfx_fb_t;

void gfx_clear(gfx_fb_t *fb);
void gfx_pixel(gfx_fb_t *fb, int x, int y, bool on);
void gfx_hline(gfx_fb_t *fb, int x, int y, int w);
void gfx_vline(gfx_fb_t *fb, int x, int y, int h);
void gfx_fill_rect(gfx_fb_t *fb, int x, int y, int w, int h, bool on);
// Column-major bitmap, h <= 8 rows per column byte, LSB on top. Each source pixel becomes scale x scale.
void gfx_bitmap(gfx_fb_t *fb, int x, int y, const uint8_t *cols, int w, int h, int scale);
// Draws ASCII text (unknown chars become '?'). Returns the x just after the last glyph.
int gfx_text(gfx_fb_t *fb, int x, int y, const char *s, int scale);
// Pixel width of s at scale, for centring.
int gfx_text_width(const char *s, int scale);
