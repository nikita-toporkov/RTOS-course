// Unity tests for the pure game logic (Architecture.md §8, M4). Run: pio test -e native
#include <math.h>
#include <unity.h>

#include "app_config.h"
#include "game.h"

static game_t g;

static const float FACE = (float)(PADDLE_X + PADDLE_W);

void setUp(void)
{
    game_reset(&g, 1234u);
}

void tearDown(void) {}

// Put the paddle exactly at a top edge (no easing left) for deterministic hit tests.
static void park_paddle(float top)
{
    g.paddle_y = top;
    g.paddle_target = top;
}

// Ball heading straight left, one tick away from crossing the paddle face, centred on the paddle.
static void ball_toward_paddle(float y_offset_from_centre)
{
    g.ball_x = FACE + 1.0f;
    g.ball_y = g.paddle_y + PADDLE_H * 0.5f - BALL_SIZE * 0.5f + y_offset_from_centre;
    g.vx = -g.speed;
    g.vy = 0.0f;
}

// ---- reset / serve ----

static void test_reset_initial_state(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, g.score);
    TEST_ASSERT_FALSE(g.over);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, BALL_SPEED_START, g.speed);
    TEST_ASSERT_TRUE(g.vx > 0.0f);   // serve goes toward the right wall
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, BALL_SPEED_START, hypotf(g.vx, g.vy));
    float angle = atan2f(g.vy, g.vx) * 57.29578f;
    TEST_ASSERT_TRUE(fabsf(angle) <= SERVE_ANGLE_MAX_DEG + 1e-3f);
}

static void test_serve_is_deterministic_per_seed(void)
{
    game_t a, b, c;
    game_reset(&a, 42u);
    game_reset(&b, 42u);
    game_reset(&c, 43u);
    TEST_ASSERT_EQUAL_FLOAT(a.vy, b.vy);
    TEST_ASSERT_TRUE(a.vy != c.vy);
}

static void test_seed_zero_still_serves(void)
{
    game_reset(&g, 0u);
    TEST_ASSERT_TRUE(g.rng != 0u);
    TEST_ASSERT_TRUE(g.vx > 0.0f);
}

// ---- wall bounces ----

static void test_top_wall_bounce(void)
{
    g.ball_x = 60.0f;
    g.ball_y = FIELD_Y_MIN + 0.5f;
    g.vx = 1.0f;
    g.vy = -1.0f;
    TEST_ASSERT_EQUAL(GE_NONE, game_step(&g));
    TEST_ASSERT_TRUE(g.vy > 0.0f);
    TEST_ASSERT_TRUE(g.ball_y >= FIELD_Y_MIN);
}

static void test_bottom_wall_bounce(void)
{
    const float y_max = (float)(FIELD_Y_MAX + 1 - BALL_SIZE);
    g.ball_x = 60.0f;
    g.ball_y = y_max - 0.5f;
    g.vx = 1.0f;
    g.vy = 1.0f;
    TEST_ASSERT_EQUAL(GE_NONE, game_step(&g));
    TEST_ASSERT_TRUE(g.vy < 0.0f);
    TEST_ASSERT_TRUE(g.ball_y <= y_max);
}

static void test_right_wall_bounce(void)
{
    const float x_max = (float)(FIELD_X_MAX - BALL_SIZE);
    g.ball_x = x_max - 0.5f;
    g.ball_y = 30.0f;
    g.vx = 1.5f;
    g.vy = 0.0f;
    TEST_ASSERT_EQUAL(GE_NONE, game_step(&g));
    TEST_ASSERT_TRUE(g.vx < 0.0f);
    TEST_ASSERT_TRUE(g.ball_x <= x_max);
    TEST_ASSERT_EQUAL_UINT16(0, g.score);   // walls don't score
}

// ---- paddle hit ----

static void test_paddle_hit_raises_score_and_speed(void)
{
    park_paddle(30.0f);
    ball_toward_paddle(0.0f);
    TEST_ASSERT_EQUAL(GE_HIT, game_step(&g));
    TEST_ASSERT_EQUAL_UINT16(1, g.score);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, BALL_SPEED_START * BALL_SPEED_GAIN, g.speed);
    TEST_ASSERT_TRUE(g.vx > 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, g.vy);   // centre hit -> straight back
    TEST_ASSERT_TRUE(g.ball_x >= FACE);            // placed outside the paddle
}

static void test_paddle_hit_no_double_hit(void)
{
    park_paddle(30.0f);
    ball_toward_paddle(0.0f);
    TEST_ASSERT_EQUAL(GE_HIT, game_step(&g));
    TEST_ASSERT_EQUAL(GE_NONE, game_step(&g));
    TEST_ASSERT_EQUAL_UINT16(1, g.score);
}

static void test_paddle_hit_offset_sets_angle(void)
{
    park_paddle(30.0f);
    ball_toward_paddle(-6.0f);   // upper part of the paddle
    TEST_ASSERT_EQUAL(GE_HIT, game_step(&g));
    TEST_ASSERT_TRUE(g.vy < 0.0f);
    float up = atan2f(g.vy, g.vx) * 57.29578f;

    setUp();
    park_paddle(30.0f);
    ball_toward_paddle(+6.0f);   // lower part
    TEST_ASSERT_EQUAL(GE_HIT, game_step(&g));
    TEST_ASSERT_TRUE(g.vy > 0.0f);
    float down = atan2f(g.vy, g.vx) * 57.29578f;

    TEST_ASSERT_FLOAT_WITHIN(1e-3f, -up, down);   // symmetric
    TEST_ASSERT_TRUE(fabsf(up) <= BOUNCE_ANGLE_MAX_DEG + 1e-3f);
}

static void test_paddle_edge_hit_capped_at_max_angle(void)
{
    park_paddle(30.0f);
    ball_toward_paddle(PADDLE_H * 0.5f + BALL_SIZE * 0.5f - 0.1f);   // just grazing the bottom tip
    TEST_ASSERT_EQUAL(GE_HIT, game_step(&g));
    float a = atan2f(g.vy, g.vx) * 57.29578f;
    TEST_ASSERT_TRUE(a > 0.0f && a <= BOUNCE_ANGLE_MAX_DEG + 1e-3f);
}

// ---- miss ----

static void test_miss_gives_ge_miss(void)
{
    park_paddle((float)FIELD_Y_MIN);      // paddle at the top
    g.ball_x = 20.0f;
    g.ball_y = (float)(FIELD_Y_MAX - 5);  // ball near the bottom
    g.vx = -2.0f;
    g.vy = 0.0f;
    game_event_t ev = GE_NONE;
    for (int i = 0; i < 50 && ev == GE_NONE; i++) {
        ev = game_step(&g);
    }
    TEST_ASSERT_EQUAL(GE_MISS, ev);
    TEST_ASSERT_TRUE(g.over);
    TEST_ASSERT_EQUAL_UINT16(0, g.score);
}

static void test_step_after_miss_is_noop(void)
{
    g.over = true;
    float x = g.ball_x;
    TEST_ASSERT_EQUAL(GE_NONE, game_step(&g));
    TEST_ASSERT_EQUAL_FLOAT(x, g.ball_x);
}

// ---- speed cap ----

static void test_speed_cap(void)
{
    for (int i = 0; i < 40; i++) {
        park_paddle(30.0f);
        ball_toward_paddle(0.0f);
        TEST_ASSERT_EQUAL(GE_HIT, game_step(&g));
        TEST_ASSERT_TRUE(g.speed <= BALL_SPEED_MAX + 1e-5f);
    }
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, BALL_SPEED_MAX, g.speed);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, BALL_SPEED_MAX, hypotf(g.vx, g.vy));
    TEST_ASSERT_EQUAL_UINT16(40, g.score);
}

// ---- paddle target / clamp / smoothing ----

static void test_paddle_clamp(void)
{
    game_set_paddle_target(&g, 5.0f);
    TEST_ASSERT_EQUAL_FLOAT(game_paddle_y_max(), g.paddle_target);
    game_set_paddle_target(&g, -5.0f);
    TEST_ASSERT_EQUAL_FLOAT((float)FIELD_Y_MIN, g.paddle_target);
    for (int i = 0; i < 100; i++) {
        game_step(&g);
        g.over = false;   // keep easing even if the served ball got missed meanwhile
    }
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, (float)FIELD_Y_MIN, g.paddle_y);
    TEST_ASSERT_TRUE(g.paddle_y + PADDLE_H <= FIELD_Y_MAX + 1);
}

static void test_paddle_target_linear(void)
{
    game_set_paddle_target(&g, 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, (FIELD_Y_MIN + game_paddle_y_max()) * 0.5f, g.paddle_target);
}

static void test_paddle_smoothing_halfway(void)
{
    park_paddle(20.0f);
    game_set_paddle_target(&g, 1.0f);
    float target = g.paddle_target;
    game_step(&g);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 20.0f + PADDLE_SMOOTH * (target - 20.0f), g.paddle_y);
}

// ---- invariant over a long auto-played game ----

static void test_long_play_stays_in_field(void)
{
    game_reset(&g, 7u);
    for (int i = 0; i < 20000; i++) {
        // Perfect player: aim the paddle centre at the ball.
        float span = game_paddle_y_max() - FIELD_Y_MIN;
        float want = g.ball_y + BALL_SIZE * 0.5f - PADDLE_H * 0.5f;
        game_set_paddle_target(&g, (want - FIELD_Y_MIN) / span * 2.0f - 1.0f);
        game_event_t ev = game_step(&g);
        TEST_ASSERT_TRUE(ev != GE_MISS);
        TEST_ASSERT_TRUE(g.ball_y >= FIELD_Y_MIN && g.ball_y + BALL_SIZE <= FIELD_Y_MAX + 1);
        TEST_ASSERT_TRUE(g.ball_x + BALL_SIZE <= FIELD_X_MAX);
        TEST_ASSERT_TRUE(g.speed <= BALL_SPEED_MAX + 1e-5f);
    }
    TEST_ASSERT_TRUE(g.score > 10);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_reset_initial_state);
    RUN_TEST(test_serve_is_deterministic_per_seed);
    RUN_TEST(test_seed_zero_still_serves);
    RUN_TEST(test_top_wall_bounce);
    RUN_TEST(test_bottom_wall_bounce);
    RUN_TEST(test_right_wall_bounce);
    RUN_TEST(test_paddle_hit_raises_score_and_speed);
    RUN_TEST(test_paddle_hit_no_double_hit);
    RUN_TEST(test_paddle_hit_offset_sets_angle);
    RUN_TEST(test_paddle_edge_hit_capped_at_max_angle);
    RUN_TEST(test_miss_gives_ge_miss);
    RUN_TEST(test_step_after_miss_is_noop);
    RUN_TEST(test_speed_cap);
    RUN_TEST(test_paddle_clamp);
    RUN_TEST(test_paddle_target_linear);
    RUN_TEST(test_paddle_smoothing_halfway);
    RUN_TEST(test_long_play_stays_in_field);
    return UNITY_END();
}
