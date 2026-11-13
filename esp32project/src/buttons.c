#include "buttons.h"

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "app_ipc.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/task.h"

static const char *TAG = "btn";

static const gpio_num_t s_gpio[BTN_COUNT] = {[BTN_A] = BTN_A_GPIO, [BTN_B] = BTN_B_GPIO};
static const char s_name[BTN_COUNT] = {[BTN_A] = 'A', [BTN_B] = 'B'};

static void IRAM_ATTR button_isr(void *arg)
{
    btn_id_t id = (btn_id_t)(uintptr_t)arg;
    BaseType_t woken = pdFALSE;
    // RTOS[isr]: defer all work to button_task; if the queue is full the edge is just dropped
    xQueueSendFromISR(btn_isr_queue, &id, &woken);
    // RTOS[isr]: switch to button_task right away if it outranks the interrupted task
    portYIELD_FROM_ISR(woken);
}

static void buttons_gpio_init(void)
{
    const gpio_config_t io = {
        .pin_bit_mask = (1ULL << BTN_A_GPIO) | (1ULL << BTN_B_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,   // button pulls to GND, so idle = HIGH
        .intr_type = GPIO_INTR_NEGEDGE,     // press = falling edge
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    for (int i = 0; i < BTN_COUNT; i++) {
        ESP_ERROR_CHECK(gpio_isr_handler_add(s_gpio[i], button_isr, (void *)(uintptr_t)i));
    }
}

static void button_task(void *arg)
{
    (void)arg;
    TickType_t last_accept[BTN_COUNT] = {0};
    bool ever_accepted[BTN_COUNT] = {false};

    for (;;) {
        btn_id_t id;
        // RTOS[queue]: sleep until the ISR reports an edge; no polling
        xQueueReceive(btn_isr_queue, &id, portMAX_DELAY);
        if (id >= BTN_COUNT) {
            continue;
        }

        // RTOS[task]: one-shot wait for contact bounce to settle (not a periodic loop)
        vTaskDelay(pdMS_TO_TICKS(BTN_DEBOUNCE_MS));
        if (gpio_get_level(s_gpio[id]) != 0) {
            continue;   // released again: bounce or glitch
        }

        TickType_t now = xTaskGetTickCount();
        if (ever_accepted[id] && (now - last_accept[id]) < pdMS_TO_TICKS(BTN_LOCKOUT_MS)) {
            continue;   // bounce edges queued behind a press we already accepted
        }
        last_accept[id] = now;
        ever_accepted[id] = true;

        ESP_LOGI(TAG, "press %c", s_name[id]);
        const btn_event_t ev = {.id = id};
        // RTOS[queue]: non-blocking; if game_task is far behind, dropping a press beats stalling input
        xQueueSend(ui_event_queue, &ev, 0);
    }
}

void buttons_start(void)
{
    buttons_gpio_init();
    // RTOS[task]: prio 5, just below imu_task; presses are rare but should feel instant
    BaseType_t ok = xTaskCreatePinnedToCore(button_task, "button_task", BUTTON_TASK_STACK, NULL,
                                            BUTTON_TASK_PRIO, NULL, APP_CORE);
    configASSERT(ok == pdPASS);
}
