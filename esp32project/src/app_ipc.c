#include "app_ipc.h"

SemaphoreHandle_t i2c_mutex;
EventGroupHandle_t sys_events;
QueueHandle_t frame_free_queue;
QueueHandle_t frame_ready_queue;
gfx_fb_t frame_buf[FRAME_BUF_COUNT];
QueueHandle_t imu_mailbox;
QueueHandle_t btn_isr_queue;
QueueHandle_t ui_event_queue;
QueueHandle_t storage_queue;
TimerHandle_t blink_timer;
TimerHandle_t input_lock_timer;

// Runs in the timer service task: must not block.
static void blink_timer_cb(TimerHandle_t t)
{
    (void)t;
    // RTOS[event-group]: read the current blink phase (non-blocking)
    if (xEventGroupGetBits(sys_events) & EV_BLINK) {
        // RTOS[event-group]: toggle off; render shows/hides "PRESS ANY BUTTON" from this bit
        xEventGroupClearBits(sys_events, EV_BLINK);
    } else {
        // RTOS[event-group]: toggle on
        xEventGroupSetBits(sys_events, EV_BLINK);
    }
}

static void input_lock_timer_cb(TimerHandle_t t)
{
    (void)t;
    // RTOS[event-group]: lock period over, GAME_OVER soft keys may now be used
    xEventGroupSetBits(sys_events, EV_INPUT_ENABLED);
}

#if APP_DEBUG_STATS
#include "esp_log.h"
#include "freertos/task.h"

static const char *STATS_TAG = "stats";
static TimerHandle_t stats_timer;
static TaskStatus_t s_tasks[STATS_MAX_TASKS];   // static: no malloc after init (AGENTS.md §7)

// Runs in the timer service task: snapshot + log only, never blocks on an RTOS object.
static void stats_timer_cb(TimerHandle_t t)
{
    (void)t;
    // RTOS[task]: snapshot every task's state; requires CONFIG_FREERTOS_USE_TRACE_FACILITY
    UBaseType_t n = uxTaskGetSystemState(s_tasks, STATS_MAX_TASKS, NULL);
    for (UBaseType_t i = 0; i < n; i++) {
        // ESP-IDF counts stack in bytes, so the high-water mark is bytes never used.
        ESP_LOGI(STATS_TAG, "%s hwm=%u", s_tasks[i].pcTaskName, (unsigned)s_tasks[i].usStackHighWaterMark);
    }
}

static void stats_start(void)
{
    // RTOS[timer]: auto-reload debug timer; logs stack high-water marks every STATS_PERIOD_MS
    stats_timer = xTimerCreate("stats", pdMS_TO_TICKS(STATS_PERIOD_MS), pdTRUE, NULL, stats_timer_cb);
    configASSERT(stats_timer);
    // RTOS[timer]: start now; the first report arrives after one period, once all tasks run
    xTimerStart(stats_timer, 0);
}
#endif

void app_ipc_init(void)
{
    // RTOS[mutex]: guards multi-transaction sequences on the shared I2C bus; mutex (not binary sem) for priority inheritance
    i2c_mutex = xSemaphoreCreateMutex();
    configASSERT(i2c_mutex);

    // RTOS[event-group]: READY flags let game_task wait for several tasks' init in one call
    sys_events = xEventGroupCreate();
    configASSERT(sys_events);

    // RTOS[buffer-pool]: queues of buffer indices; depth = pool size so a send never blocks
    frame_free_queue = xQueueCreate(FRAME_BUF_COUNT, sizeof(uint8_t));
    configASSERT(frame_free_queue);
    // RTOS[buffer-pool]: rendered frames waiting for display_task
    frame_ready_queue = xQueueCreate(FRAME_BUF_COUNT, sizeof(uint8_t));
    configASSERT(frame_ready_queue);

    // Every buffer starts out free.
    for (uint8_t i = 0; i < FRAME_BUF_COUNT; i++) {
        // RTOS[buffer-pool]: seed the free list; cannot fail, the queue has room for every index
        BaseType_t ok = xQueueSend(frame_free_queue, &i, 0);
        configASSERT(ok == pdTRUE);
    }

    // RTOS[mailbox]: depth 1; writer overwrites, reader peeks, so the reader always sees the newest angle
    imu_mailbox = xQueueCreate(1, sizeof(imu_sample_t));
    configASSERT(imu_mailbox);

    // RTOS[queue]: ISR-side FIFO; the ISR only enqueues, debouncing happens later in button_task
    btn_isr_queue = xQueueCreate(BTN_ISR_QUEUE_LEN, sizeof(btn_id_t));
    configASSERT(btn_isr_queue);
    // RTOS[queue]: FIFO of accepted presses, so none are lost if game_task is mid-tick
    ui_event_queue = xQueueCreate(UI_EVENT_QUEUE_LEN, sizeof(btn_event_t));
    configASSERT(ui_event_queue);

    // RTOS[queue]: hands slow NVS writes to the low-priority storage_task so game_task never stalls on flash
    storage_queue = xQueueCreate(STORAGE_QUEUE_LEN, sizeof(storage_req_t));
    configASSERT(storage_queue);

    // RTOS[timer]: auto-reload (pdTRUE), so it keeps toggling EV_BLINK until stopped; started by game_task
    blink_timer = xTimerCreate("blink", pdMS_TO_TICKS(BLINK_PERIOD_MS), pdTRUE, NULL, blink_timer_cb);
    configASSERT(blink_timer);
    // RTOS[timer]: one-shot (pdFALSE); game_task (re)starts it on every entry to GAME_OVER
    input_lock_timer = xTimerCreate("in_lock", pdMS_TO_TICKS(INPUT_LOCK_MS), pdFALSE, NULL,
                                    input_lock_timer_cb);
    configASSERT(input_lock_timer);

#if APP_DEBUG_STATS
    stats_start();
#endif
}
