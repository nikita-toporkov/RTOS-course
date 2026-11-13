// Pure game logic (Architecture.md §6.3). Host-testable: no RTOS / IDF / driver includes.
#include "game.h"

#include <math.h>

#include "app_config.h"

#define DEG2RAD(d) ((d) * 0.017453292519943295f)

// Ball top-left limits: the ball must stay fully inside the field and left of the right wall line.
static const float BALL_Y_MIN = (float)FIELD_Y_MIN;
static const float BALL_Y_MAX = (float)(FIELD_Y_MAX + 1 - BALL_SIZE);
static const float BALL_X_MAX = (float)(FIELD_X_MAX - BALL_SIZE);
// The paddle's front face: a ball whose left edge crosses this line may be returned.
static const float PADDLE_FACE = (float)(PADDLE_X + PADDLE_W);

float game_paddle_y_max(void)
{
    return (float)(FIELD_Y_MAX + 1 - PADDLE_H);
}

// xorshift32 (Marsaglia). Deterministic per seed, so tests do not depend on rand().
static uint32_t rng_next(game_t *g)
{
    uint32_t x = g->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

// Uniform-ish float in [-1, 1].
static float rng_signed_unit(game_t *g)
{
    return (float)(rng_next(g) >> 8) / (float)(1u << 23) - 1.0f;
}

static void set_velocity(game_t *g, float angle_deg)
{
    g->vx = g->speed * cosf(DEG2RAD(angle_deg));   // always > 0: toward the right wall
    g->vy = g->speed * sinf(DEG2RAD(angle_deg));
}

static void serve(game_t *g)
{
    g->ball_x = (float)(FIELD_X_MIN + FIELD_X_MAX - BALL_SIZE) * 0.5f;
    g->ball_y = (BALL_Y_MIN + BALL_Y_MAX) * 0.5f;
    set_velocity(g, rng_signed_unit(g) * SERVE_ANGLE_MAX_DEG);
}

void game_reset(game_t *g, uint32_t seed)
{
    g->rng = seed ? seed : GAME_RNG_DEFAULT_SEED;
    g->score = 0;
    g->over = false;
    g->speed = BALL_SPEED_START;
    g->paddle_y = (FIELD_Y_MIN + game_paddle_y_max()) * 0.5f;
    g->paddle_target = g->paddle_y;
    serve(g);
}

void game_set_paddle_target(game_t *g, float norm)
{
    norm = fmaxf(-1.0f, fminf(1.0f, norm));
    const float top = (float)FIELD_Y_MIN;
    g->paddle_target = top + (norm + 1.0f) * 0.5f * (game_paddle_y_max() - top);
}

// Mirror the ball off the top, bottom and right walls (reflection keeps the overshoot distance).
static void bounce_walls(game_t *g)
{
    if (g->ball_y < BALL_Y_MIN) {
        g->ball_y = 2.0f * BALL_Y_MIN - g->ball_y;
        g->vy = -g->vy;
    } else if (g->ball_y > BALL_Y_MAX) {
        g->ball_y = 2.0f * BALL_Y_MAX - g->ball_y;
        g->vy = -g->vy;
    }
    if (g->ball_x > BALL_X_MAX) {
        g->ball_x = 2.0f * BALL_X_MAX - g->ball_x;
        g->vx = -g->vx;
    }
}

// Ball crossed the paddle face this tick: return it if the two overlap vertically.
static bool try_paddle_hit(game_t *g)
{
    const float ball_bottom = g->ball_y + BALL_SIZE;
    const float pad_bottom = g->paddle_y + PADDLE_H;
    if (ball_bottom <= g->paddle_y || g->ball_y >= pad_bottom) {
        return false;
    }
    // Offset of the ball centre from the paddle centre, -1 (top tip) .. +1 (bottom tip).
    const float reach = (PADDLE_H + BALL_SIZE) * 0.5f;
    float offset = ((g->ball_y + BALL_SIZE * 0.5f) - (g->paddle_y + PADDLE_H * 0.5f)) / reach;
    offset = fmaxf(-1.0f, fminf(1.0f, offset));

    g->speed = fminf(g->speed * BALL_SPEED_GAIN, BALL_SPEED_MAX);
    set_velocity(g, offset * BOUNCE_ANGLE_MAX_DEG);
    g->ball_x = PADDLE_FACE;   // just outside the paddle so the next tick can't hit again
    g->score++;
    return true;
}

game_event_t game_step(game_t *g)
{
    if (g->over) {
        return GE_NONE;
    }
    g->paddle_y += PADDLE_SMOOTH * (g->paddle_target - g->paddle_y);

    const float prev_x = g->ball_x;
    g->ball_x += g->vx;
    g->ball_y += g->vy;
    bounce_walls(g);

    if (g->vx < 0.0f && prev_x >= PADDLE_FACE && g->ball_x < PADDLE_FACE && try_paddle_hit(g)) {
        return GE_HIT;
    }
    if (g->ball_x < (float)FIELD_X_MIN) {
        g->over = true;
        return GE_MISS;
    }
    return GE_NONE;
}
