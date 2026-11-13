// Screen layouts (Architecture.md §6.2). Pure C: gfx + game state only.
#include "render.h"

#include <math.h>
#include <stdio.h>

#include "app_config.h"

#define HUD_SEP_Y   8                          // separator line under the HUD row
#define SOFTKEY_Y   (OLED_HEIGHT - FONT_ROW_H)  // bottom text row
#define FONT_ROW_H  8                          // 7 px glyph + 1 px gap

static void text_centred(gfx_fb_t *fb, int y, const char *s, int scale)
{
    gfx_text(fb, (OLED_WIDTH - gfx_text_width(s, scale)) / 2, y, s, scale);
}

static void text_right(gfx_fb_t *fb, int y, const char *s)
{
    gfx_text(fb, OLED_WIDTH - gfx_text_width(s, 1), y, s, 1);
}

// Left soft key = BTN_A, right soft key = BTN_B.
static void soft_keys(gfx_fb_t *fb, const char *left, const char *right)
{
    gfx_text(fb, 0, SOFTKEY_Y, left, 1);
    text_right(fb, SOFTKEY_Y, right);
}

// HUD + separator + right wall + paddle + optional ball: shared by READY and PLAYING.
static void draw_field(gfx_fb_t *fb, const game_t *g, uint16_t hiscore, bool with_ball)
{
    char s[16];
    snprintf(s, sizeof(s), "SCORE %u", (unsigned)g->score);
    gfx_text(fb, 0, 0, s, 1);
    snprintf(s, sizeof(s), "HI %u", (unsigned)hiscore);
    text_right(fb, 0, s);
    gfx_hline(fb, 0, HUD_SEP_Y, OLED_WIDTH);
    gfx_vline(fb, FIELD_X_MAX, FIELD_Y_MIN, FIELD_Y_MAX - FIELD_Y_MIN + 1);

    gfx_fill_rect(fb, PADDLE_X, (int)lroundf(g->paddle_y), PADDLE_W, PADDLE_H, true);
    if (with_ball) {
        gfx_fill_rect(fb, (int)lroundf(g->ball_x), (int)lroundf(g->ball_y), BALL_SIZE, BALL_SIZE, true);
    }
}

void render_splash(gfx_fb_t *fb, int ball_x, int ball_y, bool blink_on)
{
    gfx_clear(fb);
    text_centred(fb, 4, "PONG", 2);
    if (blink_on) {
        text_centred(fb, 44, "PRESS ANY BUTTON", 1);
    }
    gfx_fill_rect(fb, ball_x, ball_y, BALL_SIZE, BALL_SIZE, true);
}

void render_menu(gfx_fb_t *fb, uint16_t hiscore)
{
    char s[8];
    gfx_clear(fb);
    text_centred(fb, 10, "HIGHSCORE", 1);
    snprintf(s, sizeof(s), "%u", (unsigned)hiscore);
    text_centred(fb, 24, s, 2);
    soft_keys(fb, "<PLAY>", "<BACK>");
}

void render_ready(gfx_fb_t *fb, const game_t *g, uint16_t hiscore, int digit)
{
    char s[4];
    gfx_clear(fb);
    draw_field(fb, g, hiscore, false);
    snprintf(s, sizeof(s), "%d", digit);
    text_centred(fb, 26, s, 3);
}

void render_playing(gfx_fb_t *fb, const game_t *g, uint16_t hiscore)
{
    gfx_clear(fb);
    draw_field(fb, g, hiscore, true);
}

void render_game_over(gfx_fb_t *fb, uint16_t score, bool new_record, bool show_keys)
{
    char s[16];
    gfx_clear(fb);
    text_centred(fb, 2, "GAME OVER", 2);
    snprintf(s, sizeof(s), "SCORE %u", (unsigned)score);
    text_centred(fb, 22, s, 1);
    if (new_record) {
        text_centred(fb, 34, "NEW HIGHSCORE!", 1);
    }
    if (show_keys) {
        soft_keys(fb, "<AGAIN>", "<EXIT>");
    }
}

void render_error(gfx_fb_t *fb, const char *msg)
{
    gfx_clear(fb);
    text_centred(fb, (OLED_HEIGHT - FONT_ROW_H) / 2, msg, 1);
}
