// app_main: create RTOS objects, init the bus, create tasks (Architecture.md §4.1).
#include <math.h>
#include <stdio.h>

#include "app_config.h"
#include "app_ipc.h"
#include "bsp_i2c.h"
#include "buttons.h"
#include "display_task.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "imu_task.h"
#include "freertos/task.h"
#include "gfx.h"

static const char *TAG = "main";

#if APP_DISPLAY_TEST_PATTERN
// M1 bring-up only: stands in for game_task as the frame producer until M5.
// M3: count accepted presses (stand-in reader of ui_event_queue until game_task exists).
static void drain_buttons(unsigned presses[BTN_COUNT])
{
    btn_event_t ev;
    // RTOS[queue]: non-blocking drain, the same pattern game_task will use each tick
    while (xQueueReceive(ui_event_queue, &ev, 0) == pdTRUE) {
        if (ev.id < BTN_COUNT) {
            presses[ev.id]++;
        }
    }
}

static void draw_test_frame(gfx_fb_t *fb, unsigned frame, const unsigned presses[BTN_COUNT])
{
    char line[24];
    gfx_clear(fb);
    // Border: proves all four edges (segment remap / COM scan direction) are right.
    gfx_hline(fb, 0, 0, OLED_WIDTH);
    gfx_hline(fb, 0, OLED_HEIGHT - 1, OLED_WIDTH);
    gfx_vline(fb, 0, 0, OLED_HEIGHT);
    gfx_vline(fb, OLED_WIDTH - 1, 0, OLED_HEIGHT);

    const char *title = "PONG";
    gfx_text(fb, (OLED_WIDTH - gfx_text_width(title, 2)) / 2, 4, title, 2);
    gfx_text(fb, 4, 22, "TiltPong " APP_VERSION, 1);
    snprintf(line, sizeof(line), "BTN A:%u B:%u", presses[BTN_A], presses[BTN_B]);
    gfx_text(fb, 4, 32, line, 1);
    snprintf(line, sizeof(line), "frame %u", frame);
    gfx_text(fb, 4, 42, line, 1);

    // Moving bar: shows that both pool buffers keep cycling.
    int x = 2 + (int)(frame % (OLED_WIDTH - 8));
    gfx_fill_rect(fb, x, 54, 4, 6, true);

    // M2: live tilt angle + a bar on the right edge that follows it (±TILT_MAX_DEG -> top..bottom).
    imu_sample_t s;
    // RTOS[mailbox]: peek, not receive, so the newest sample stays for other readers
    if (xQueuePeek(imu_mailbox, &s, 0) == pdTRUE) {
        snprintf(line, sizeof(line), "angle %+.1f", s.angle_deg);
        gfx_text(fb, 64, 42, line, 1);
        float n = fmaxf(-1.0f, fminf(1.0f, s.angle_deg / TILT_MAX_DEG));
        int y = (int)((n + 1.0f) * 0.5f * (OLED_HEIGHT - 2 - 14)) + 1;
        gfx_fill_rect(fb, OLED_WIDTH - 5, y, 3, 14, true);
    }
}

static void run_test_pattern(void)
{
    // RTOS[event-group]: wait (bounded) until display_task has initialised the panel
    EventBits_t bits = xEventGroupWaitBits(sys_events, EV_DISPLAY_READY, pdFALSE, pdTRUE,
                                           pdMS_TO_TICKS(APP_READY_TIMEOUT_MS));
    if (!(bits & EV_DISPLAY_READY)) {
        ESP_LOGE(TAG, "display not ready, skipping test pattern");
        return;
    }

    unsigned dropped = 0;
    unsigned presses[BTN_COUNT] = {0};
    TickType_t wake = xTaskGetTickCount();
#if TEST_PATTERN_FRAMES == 0
    for (unsigned f = 0;; f++) {   // run until reset
#else
    for (unsigned f = 0; f < TEST_PATTERN_FRAMES; f++) {
#endif
        drain_buttons(presses);
        uint8_t idx;
        // RTOS[buffer-pool]: grab a free buffer without waiting; none free -> drop this frame
        if (xQueueReceive(frame_free_queue, &idx, 0) == pdTRUE) {
            draw_test_frame(&frame_buf[idx], f, presses);
            // RTOS[buffer-pool]: pass ownership to display_task; room is guaranteed (depth = pool size)
            xQueueSend(frame_ready_queue, &idx, 0);
        } else {
            dropped++;
        }
        // RTOS[delay-until]: fixed frame period that doesn't drift with draw time
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(TEST_PATTERN_PERIOD_MS));
    }
    ESP_LOGI(TAG, "test pattern done frames=%u dropped=%u", TEST_PATTERN_FRAMES, dropped);
}
#endif

void app_main(void)
{
    ESP_LOGI(TAG, "TiltPong " APP_VERSION " boot");

    app_ipc_init();
    bsp_i2c_init();
    bsp_i2c_scan();

    // One shared GPIO ISR service for the IMU INT pin (M2) and the buttons (M3).
    ESP_ERROR_CHECK(gpio_install_isr_service(0));

    display_task_start();
    imu_task_start();
    buttons_start();

#if APP_DISPLAY_TEST_PATTERN
    run_test_pattern();
#endif
    // Returning deletes the app_main task.
}
