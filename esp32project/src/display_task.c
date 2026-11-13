#include "display_task.h"

#include <stdbool.h>

#include "app_config.h"
#include "app_ipc.h"
#include "esp_log.h"
#include "freertos/task.h"
#include "ssd1306.h"

static const char *TAG = "display";

static const gfx_fb_t s_blank;   // all zero: used to clear the panel once at init

static void display_task(void *arg)
{
    (void)arg;

    if (ssd1306_init() != ESP_OK || ssd1306_flush(&s_blank) != ESP_OK) {
        ESP_LOGE(TAG, "init failed");
        // RTOS[task]: nothing to drive; without EV_DISPLAY_READY the game side skips rendering
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "ready");
    // RTOS[event-group]: tell game_task the display can accept frames
    xEventGroupSetBits(sys_events, EV_DISPLAY_READY);

    bool failing = false;
    for (;;) {
        uint8_t idx;
        // RTOS[buffer-pool]: sleep until a rendered buffer arrives; this is the task's only wait
        xQueueReceive(frame_ready_queue, &idx, portMAX_DELAY);

        esp_err_t err = ssd1306_flush(&frame_buf[idx]);
        // Log only on transitions so a dead bus doesn't flood the console at frame rate.
        if ((err != ESP_OK) != failing) {
            failing = (err != ESP_OK);
            if (failing) {
                ESP_LOGE(TAG, "flush failed: %s", esp_err_to_name(err));
            } else {
                ESP_LOGI(TAG, "flush recovered");
            }
        }

        // RTOS[buffer-pool]: hand the buffer back; never blocks, the queue holds every index
        xQueueSend(frame_free_queue, &idx, 0);
    }
}

void display_task_start(void)
{
    // RTOS[task]: prio 3, below input/game so a slow flush never delays physics
    BaseType_t ok = xTaskCreatePinnedToCore(display_task, "display_task", DISPLAY_TASK_STACK,
                                            NULL, DISPLAY_TASK_PRIO, NULL, APP_CORE);
    configASSERT(ok == pdPASS);
}
