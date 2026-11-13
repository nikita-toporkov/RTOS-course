#include "app_ipc.h"

SemaphoreHandle_t i2c_mutex;
EventGroupHandle_t sys_events;
QueueHandle_t frame_free_queue;
QueueHandle_t frame_ready_queue;
gfx_fb_t frame_buf[FRAME_BUF_COUNT];
QueueHandle_t imu_mailbox;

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
}
