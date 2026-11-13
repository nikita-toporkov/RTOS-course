#pragma once
// Single place for all RTOS object handles and message types (Architecture.md §5).

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/timers.h"

#include "app_config.h"
#include "gfx.h"

// ---- sys_events bits (Architecture.md §5) ----
#define EV_DISPLAY_READY  BIT0
#define EV_IMU_READY      BIT1
#define EV_STORAGE_READY  BIT2
#define EV_IMU_ERROR      BIT3
#define EV_BLINK          BIT4
#define EV_INPUT_ENABLED  BIT5

// ---- Message types (Architecture.md §5) ----
typedef struct {
    float angle_deg;
    uint32_t t_ms;
} imu_sample_t;

typedef struct {
    uint16_t hiscore;
} storage_req_t;

typedef enum { BTN_A = 0, BTN_B = 1 } btn_id_t;
#define BTN_COUNT 2

typedef struct {
    btn_id_t id;
} btn_event_t;

extern SemaphoreHandle_t i2c_mutex;
extern EventGroupHandle_t sys_events;

// Buffer pool: a uint8_t index into frame_buf travels between these two queues.
// Whoever holds an index owns that buffer exclusively; the buffers themselves are never copied.
extern QueueHandle_t frame_free_queue;    // display_task -> game side (empty buffers)
extern QueueHandle_t frame_ready_queue;   // game side -> display_task (rendered buffers)
extern gfx_fb_t frame_buf[FRAME_BUF_COUNT];

extern QueueHandle_t imu_mailbox;         // imu_task -> game side, depth 1, always the newest sample
extern QueueHandle_t btn_isr_queue;       // GPIO ISR -> button_task, btn_id_t (raw, undebounced edges)
extern QueueHandle_t ui_event_queue;      // button_task -> game side, btn_event_t (accepted presses)

extern QueueHandle_t storage_queue;       // game_task -> storage_task, storage_req_t (new records only)

extern TimerHandle_t blink_timer;        // auto-reload BLINK_PERIOD_MS: toggles EV_BLINK
extern TimerHandle_t input_lock_timer;    // one-shot INPUT_LOCK_MS: sets EV_INPUT_ENABLED

// Create every RTOS object. Called once from app_main before any task starts.
void app_ipc_init(void);
