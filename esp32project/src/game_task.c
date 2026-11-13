// State machine + fixed tick (Architecture.md §4.4, §6.1). All game data lives on this task's stack.
#include "game_task.h"

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "app_ipc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "game.h"
#include "render.h"
#include "storage.h"

static const char *TAG = "game";

typedef enum { ST_BOOT_SPLASH, ST_MENU, ST_READY, ST_PLAYING, ST_GAME_OVER, ST_ERROR } state_t;
static const char *const STATE_NAME[] = {
    "BOOT_SPLASH", "MENU", "READY", "PLAYING", "GAME_OVER", "ERROR",
};

#define READY_TICKS (READY_MS / GAME_TICK_MS)

typedef struct {
    state_t state;
    uint32_t state_ticks;           // ticks spent in the current state
    game_t game;
    uint16_t hiscore;               // cache; loaded once from storage, persisted via storage_queue
    bool new_record;
    float angle;                    // newest tilt angle from imu_mailbox
    bool angle_valid;
    float neutral;                  // captured in READY
    float ring[NEUTRAL_SAMPLES];
    unsigned ring_n, ring_i;
    float sx, sy, svx, svy;         // BOOT_SPLASH bouncing ball
} ctx_t;

static void enter_state(ctx_t *c, state_t next)
{
    ESP_LOGI(TAG, "state %s -> %s", STATE_NAME[c->state], STATE_NAME[next]);
    c->state = next;
    c->state_ticks = 0;

    switch (next) {
    case ST_READY:
        game_reset(&c->game, (uint32_t)esp_timer_get_time());   // press time is a fine seed
        c->ring_n = 0;
        c->ring_i = 0;
        break;
    case ST_GAME_OVER:
        c->new_record = c->game.score > c->hiscore;
        if (c->new_record) {
            c->hiscore = c->game.score;
            const storage_req_t req = {.hiscore = c->hiscore};
            // RTOS[queue]: offload the NVS write; non-blocking, a full queue only loses an older record
            if (xQueueSend(storage_queue, &req, 0) != pdTRUE) {
                ESP_LOGW(TAG, "storage queue full, hi=%u not saved", (unsigned)c->hiscore);
            }
        }
        ESP_LOGI(TAG, "over score=%u hi=%u new=%d", (unsigned)c->game.score, (unsigned)c->hiscore,
                 c->new_record);
        // RTOS[event-group]: lock the soft keys so a wild press can't skip the result screen
        xEventGroupClearBits(sys_events, EV_INPUT_ENABLED);
        // RTOS[timer]: (re)start the one-shot; its callback sets EV_INPUT_ENABLED after INPUT_LOCK_MS
        xTimerReset(input_lock_timer, 0);
        break;
    default:
        break;
    }
}

static void on_button(ctx_t *c, btn_id_t id)
{
    switch (c->state) {
    case ST_BOOT_SPLASH:
        enter_state(c, ST_MENU);
        break;
    case ST_MENU:
        enter_state(c, id == BTN_A ? ST_READY : ST_BOOT_SPLASH);
        break;
    case ST_GAME_OVER:
        // RTOS[event-group]: non-blocking check of the flag set by input_lock_timer
        if (xEventGroupGetBits(sys_events) & EV_INPUT_ENABLED) {
            enter_state(c, id == BTN_A ? ST_READY : ST_BOOT_SPLASH);
        }
        break;
    default:   // READY, PLAYING, ERROR: buttons ignored (§6.1)
        break;
    }
}

static void read_inputs(ctx_t *c)
{
    btn_event_t ev;
    // RTOS[queue]: drain every press queued since the last tick, without blocking
    while (xQueueReceive(ui_event_queue, &ev, 0) == pdTRUE) {
        on_button(c, ev.id);
    }
    imu_sample_t s;
    // RTOS[mailbox]: peek the newest angle; leaves it in place, never waits
    if (xQueuePeek(imu_mailbox, &s, 0) == pdTRUE) {
        c->angle = s.angle_deg;
        c->angle_valid = true;
    }
}

static void splash_step(ctx_t *c)
{
    c->sx += c->svx;
    c->sy += c->svy;
    if (c->sx < 0.0f || c->sx > (float)(OLED_WIDTH - BALL_SIZE)) {
        c->svx = -c->svx;
        c->sx += 2.0f * c->svx;
    }
    if (c->sy < 0.0f || c->sy > (float)(OLED_HEIGHT - BALL_SIZE)) {
        c->svy = -c->svy;
        c->sy += 2.0f * c->svy;
    }
}

static void ready_step(ctx_t *c)
{
    if (c->angle_valid) {
        c->ring[c->ring_i] = c->angle;
        c->ring_i = (c->ring_i + 1) % NEUTRAL_SAMPLES;
        if (c->ring_n < NEUTRAL_SAMPLES) {
            c->ring_n++;
        }
    }
    if (c->state_ticks < READY_TICKS) {
        return;
    }
    float sum = 0.0f;
    for (unsigned i = 0; i < c->ring_n; i++) {
        sum += c->ring[i];
    }
    c->neutral = c->ring_n ? sum / (float)c->ring_n : 0.0f;
    enter_state(c, ST_PLAYING);
}

static void playing_step(ctx_t *c)
{
    game_set_paddle_target(&c->game, (c->angle - c->neutral) / TILT_MAX_DEG);
    if (game_step(&c->game) == GE_MISS) {
        enter_state(c, ST_GAME_OVER);
    }
}

static void update(ctx_t *c)
{
    // RTOS[event-group]: IMU failure can be flagged at any time and overrides every state
    if (c->state != ST_ERROR && (xEventGroupGetBits(sys_events) & EV_IMU_ERROR)) {
        enter_state(c, ST_ERROR);
    }
    switch (c->state) {
    case ST_BOOT_SPLASH: splash_step(c); break;
    case ST_READY:       ready_step(c); break;
    case ST_PLAYING:     playing_step(c); break;
    default:             break;
    }
    c->state_ticks++;
}

static void draw(const ctx_t *c, gfx_fb_t *fb)
{
    // RTOS[event-group]: blink / input-lock flags are owned by the timer callbacks
    const EventBits_t bits = xEventGroupGetBits(sys_events);
    switch (c->state) {
    case ST_BOOT_SPLASH:
        render_splash(fb, (int)c->sx, (int)c->sy, (bits & EV_BLINK) != 0);
        break;
    case ST_MENU:
        render_menu(fb, c->hiscore);
        break;
    case ST_READY: {
        int digit = READY_COUNT_FROM - (int)(c->state_ticks * READY_COUNT_FROM / READY_TICKS);
        render_ready(fb, &c->game, c->hiscore, digit < 1 ? 1 : digit);
        break;
    }
    case ST_PLAYING:
        render_playing(fb, &c->game, c->hiscore);
        break;
    case ST_GAME_OVER:
        render_game_over(fb, c->game.score, c->new_record, (bits & EV_INPUT_ENABLED) != 0);
        break;
    case ST_ERROR:
        render_error(fb, "IMU NOT FOUND");
        break;
    }
}

static void render_tick(const ctx_t *c)
{
    uint8_t idx;
    // RTOS[buffer-pool]: take a free buffer without waiting; none free -> skip rendering, physics stays at 50 Hz
    if (xQueueReceive(frame_free_queue, &idx, 0) != pdTRUE) {
        return;
    }
    draw(c, &frame_buf[idx]);
    // RTOS[buffer-pool]: hand the buffer to display_task; never blocks (depth = pool size)
    xQueueSend(frame_ready_queue, &idx, 0);
}

// §4.1 step 5: wait for the other tasks' READY bits. Returns the first state to show.
static state_t wait_for_peers(ctx_t *c)
{
    const EventBits_t need = EV_DISPLAY_READY | EV_STORAGE_READY;
    // RTOS[event-group]: wait for ALL of display + storage init, bounded so a missing peer can't hang us
    EventBits_t bits = xEventGroupWaitBits(sys_events, need, pdFALSE, pdTRUE,
                                           pdMS_TO_TICKS(APP_READY_TIMEOUT_MS));
    if (!(bits & EV_DISPLAY_READY)) {
        ESP_LOGE(TAG, "display not ready");
    }
    if (bits & EV_STORAGE_READY) {
        c->hiscore = storage_get_cached_hiscore();   // safe: written before the READY bit was set
    } else {
        ESP_LOGW(TAG, "storage not ready, hiscore=0");
    }
    // RTOS[event-group]: wait for ANY of imu ready / imu error (pdFALSE = OR)
    bits = xEventGroupWaitBits(sys_events, EV_IMU_READY | EV_IMU_ERROR, pdFALSE, pdFALSE,
                               pdMS_TO_TICKS(APP_READY_TIMEOUT_MS));
    return (bits & EV_IMU_READY) && !(bits & EV_IMU_ERROR) ? ST_BOOT_SPLASH : ST_ERROR;
}

static void game_task(void *arg)
{
    (void)arg;
    ctx_t c = {
        .state = ST_BOOT_SPLASH,
        .sx = OLED_WIDTH / 3, .sy = OLED_HEIGHT / 2,
        .svx = SPLASH_BALL_VX, .svy = SPLASH_BALL_VY,
    };
    const state_t first = wait_for_peers(&c);
    if (first != ST_BOOT_SPLASH) {
        enter_state(&c, first);
    }
    // RTOS[timer]: start the auto-reload blink; it runs in the timer service task from now on
    xTimerStart(blink_timer, 0);

    // RTOS[delay-until]: anchor for the fixed 20 ms tick
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        read_inputs(&c);
        update(&c);
        render_tick(&c);
        // RTOS[delay-until]: fixed period that doesn't drift with update/render time
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(GAME_TICK_MS));
    }
}

void game_task_start(void)
{
    // RTOS[task]: prio 4, below input tasks (6, 5) so fresh samples/presses are ready, above display (3)
    BaseType_t ok = xTaskCreatePinnedToCore(game_task, "game_task", GAME_TASK_STACK, NULL,
                                            GAME_TASK_PRIO, NULL, APP_CORE);
    configASSERT(ok == pdPASS);
}
