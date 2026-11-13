#include "gfx.h"

#include <string.h>

#include "font5x7.h"

void gfx_clear(gfx_fb_t *fb)
{
    memset(fb->page, 0, sizeof(fb->page));
}

void gfx_pixel(gfx_fb_t *fb, int x, int y, bool on)
{
    // Clip silently: callers (ball, paddle) may sit partly off-screen.
    if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
        return;
    }
    uint8_t mask = (uint8_t)(1u << (y & 7));
    if (on) {
        fb->page[y >> 3][x] |= mask;
    } else {
        fb->page[y >> 3][x] &= (uint8_t)~mask;
    }
}

void gfx_fill_rect(gfx_fb_t *fb, int x, int y, int w, int h, bool on)
{
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            gfx_pixel(fb, xx, yy, on);
        }
    }
}

void gfx_hline(gfx_fb_t *fb, int x, int y, int w)
{
    gfx_fill_rect(fb, x, y, w, 1, true);
}

void gfx_vline(gfx_fb_t *fb, int x, int y, int h)
{
    gfx_fill_rect(fb, x, y, 1, h, true);
}

void gfx_bitmap(gfx_fb_t *fb, int x, int y, const uint8_t *cols, int w, int h, int scale)
{
    for (int cx = 0; cx < w; cx++) {
        for (int cy = 0; cy < h; cy++) {
            if (cols[cx] & (1u << cy)) {
                gfx_fill_rect(fb, x + cx * scale, y + cy * scale, scale, scale, true);
            }
        }
    }
}

int gfx_text(gfx_fb_t *fb, int x, int y, const char *s, int scale)
{
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c < FONT_FIRST || c > FONT_LAST) {
            c = '?';
        }
        gfx_bitmap(fb, x, y, font5x7[c - FONT_FIRST], FONT_W, FONT_H, scale);
        x += FONT_ADVANCE * scale;
    }
    return x;
}

int gfx_text_width(const char *s, int scale)
{
    int n = (int)strlen(s);
    // The last glyph has no trailing spacing column.
    return n > 0 ? (n * FONT_ADVANCE - (FONT_ADVANCE - FONT_W)) * scale : 0;
}
