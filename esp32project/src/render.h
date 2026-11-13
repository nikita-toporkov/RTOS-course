#pragma once
// Draws each screen of Architecture.md §6.2 into a framebuffer.
// Pure: only gfx + game state, no FreeRTOS / ESP-IDF includes. Every function clears fb first.

#include <stdbool.h>
#include <stdint.h>

#include "game.h"
#include "gfx.h"

void render_splash(gfx_fb_t *fb, int ball_x, int ball_y, bool blink_on);
void render_menu(gfx_fb_t *fb, uint16_t hiscore);
void render_ready(gfx_fb_t *fb, const game_t *g, uint16_t hiscore, int digit);
void render_playing(gfx_fb_t *fb, const game_t *g, uint16_t hiscore);
void render_game_over(gfx_fb_t *fb, uint16_t score, bool new_record, bool show_keys);
void render_error(gfx_fb_t *fb, const char *msg);
