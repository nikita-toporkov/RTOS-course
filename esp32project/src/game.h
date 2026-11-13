#pragma once
// Pure game logic for TiltPong solo/survival mode (Architecture.md §6.3).
// No FreeRTOS, ESP-IDF or driver headers here: this file is compiled and unit-tested on the host.

#include <stdbool.h>
#include <stdint.h>

typedef enum { GE_NONE = 0, GE_HIT, GE_MISS } game_event_t;

// All coordinates in pixels. The ball is a BALL_SIZE square; (ball_x, ball_y) is its top-left corner.
// paddle_y is the paddle's top edge. Fields are public so render.c can draw them and tests can set them up.
typedef struct {
    float ball_x, ball_y;
    float vx, vy;          // px per tick
    float speed;           // |v|, px per tick
    float paddle_y;        // current (smoothed) top edge
    float paddle_target;   // top edge the paddle is easing toward
    uint16_t score;        // successful returns
    bool over;             // set on the first miss; game_step() is then a no-op
    uint32_t rng;          // xorshift32 state (never 0)
} game_t;

// Start a new round: score 0, paddle centred, ball served from mid-field toward the right wall.
// The same seed always gives the same serve.
void game_reset(game_t *g, uint32_t seed);

// norm -1..+1 maps linearly to paddle top..bottom; values outside are clamped.
void game_set_paddle_target(game_t *g, float norm);

// Advance one tick (20 ms): ease the paddle, move the ball, resolve walls / paddle / miss.
game_event_t game_step(game_t *g);

// Lowest legal paddle top edge (paddle touching the field bottom). Exposed for render/tests.
float game_paddle_y_max(void);
