#include "imu_task.h"

#include <math.h>
#include <stdbool.h>

#include "app_config.h"
#include "app_ipc.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "mpu6050.h"

static const char *TAG = "imu";

#define WHO_AM_I_EXPECTED 0x68   // MPU-6050 RM §4.32
#define RAD_TO_DEG        (180.0f / (float)M_PI)
#define US_PER_S          1000000.0f
#define US_PER_MS         1000

// Written once before the ISR is enabled, read-only afterwards (ISR target only, not shared data).
static TaskHandle_t s_task;

#if CONFIG_IMU_USE_INT
static void IRAM_ATTR imu_int_isr(void *arg)
{
    (void)arg;
    BaseType_t woken = pdFALSE;
    // RTOS[notify]: lightest ISR->task signal; counts pulses, no queue object needed
    vTaskNotifyGiveFromISR(s_task, &woken);
    // RTOS[isr]: switch straight to imu_task if it outranks the interrupted task
    portYIELD_FROM_ISR(woken);
}

static void imu_int_enable(void)
{
    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << IMU_INT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,   // INT is push-pull active high; keep it low if unplugged
        .intr_type = GPIO_INTR_POSEDGE,         // data-ready pulse, rising edge (Architecture.md §2)
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    ESP_ERROR_CHECK(gpio_isr_handler_add(IMU_INT_GPIO, imu_int_isr, NULL));
}
#endif

// Returns false (and sets EV_IMU_ERROR) if the sensor is absent or rejects its configuration.
static bool imu_bringup(void)
{
    uint8_t id = 0;
    if (mpu6050_who_am_i(&id) != ESP_OK) {
        ESP_LOGE(TAG, "not found");
        // RTOS[event-group]: game_task switches to the ERROR screen on this bit
        xEventGroupSetBits(sys_events, EV_IMU_ERROR);
        return false;
    }
    if (id != WHO_AM_I_EXPECTED) {
        ESP_LOGW(TAG, "unexpected whoami 0x%02X (clone?), continuing", id);
    }
    if (mpu6050_init() != ESP_OK) {
        ESP_LOGE(TAG, "not found");
        // RTOS[event-group]: a NACK during configuration is treated like an absent sensor
        xEventGroupSetBits(sys_events, EV_IMU_ERROR);
        return false;
    }
#if CONFIG_IMU_USE_INT
    imu_int_enable();
#endif
    ESP_LOGI(TAG, "ready whoami=0x%02X", id);
    // RTOS[event-group]: release game_task's startup wait
    xEventGroupSetBits(sys_events, EV_IMU_READY);
    return true;
}

// Complementary filter (Architecture.md §4.2): the gyro is smooth but drifts, the accel is noisy but absolute.
static float tilt_filter(float angle, const mpu6050_raw_t *r, float dt, bool first)
{
#if IMU_TILT_AXIS == IMU_AXIS_X
    // Rotation about Y moves gravity into X; atan2(ax, az) falls as gy rises, hence the minus sign.
    float accel_deg = atan2f((float)r->ax, (float)r->az) * RAD_TO_DEG;
    float rate_dps = -(float)r->gy / IMU_GYRO_LSB_PER_DPS;
#else
    // Rotation about X moves gravity into Y; atan2(ay, az) rises with gx.
    float accel_deg = atan2f((float)r->ay, (float)r->az) * RAD_TO_DEG;
    float rate_dps = (float)r->gx / IMU_GYRO_LSB_PER_DPS;
#endif
    if (first) {
        return accel_deg;   // start from the absolute angle instead of converging from 0
    }
    return IMU_FILTER_ALPHA * (angle + rate_dps * dt) + (1.0f - IMU_FILTER_ALPHA) * accel_deg;
}

#if APP_DEBUG_IMU
// Rate-limited debug output: angle at most 5/s, measured sample rate once per second.
static void imu_debug_log(float angle, int64_t now_us)
{
    static int64_t s_last_angle_us, s_last_rate_us;
    static unsigned s_count;
    s_count++;
    if (now_us - s_last_angle_us >= IMU_DEBUG_LOG_MS * US_PER_MS) {
        s_last_angle_us = now_us;
        ESP_LOGI(TAG, "angle=%.1f", angle);
    }
    if (now_us - s_last_rate_us >= (int64_t)US_PER_S) {
        s_last_rate_us = now_us;
        ESP_LOGI(TAG, "rate=%u Hz", s_count);
        s_count = 0;
    }
}
#endif

// Block until the next sample is due: data-ready notification, or a fixed period without INT.
static void imu_wait_sample(TickType_t *wake)
{
#if CONFIG_IMU_USE_INT
    (void)wake;
    static bool s_timed_out;
    // RTOS[notify]: sleep until the ISR signals data-ready; bounded so a lost INT can't stall us forever
    uint32_t n = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(IMU_NOTIFY_TIMEOUT_MS));
    if (n == 0 && !s_timed_out) {
        ESP_LOGW(TAG, "no data-ready interrupt, reading anyway");   // logged once per outage
    }
    s_timed_out = (n == 0);
#else
    // RTOS[delay-until]: fixed 100 Hz polling when the INT line is not wired
    vTaskDelayUntil(wake, pdMS_TO_TICKS(IMU_PERIOD_MS));
#endif
}

static void imu_task(void *arg)
{
    (void)arg;
    if (!imu_bringup()) {
        // RTOS[task]: no sensor, nothing to do; game_task already saw EV_IMU_ERROR
        vTaskDelete(NULL);
        return;
    }

    float angle = 0.0f;
    bool first = true, read_failing = false;
    int64_t last_us = esp_timer_get_time();
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        imu_wait_sample(&wake);

        mpu6050_raw_t raw;
        esp_err_t err = mpu6050_read_raw(&raw);
        if ((err != ESP_OK) != read_failing) {   // log transitions only, never per sample
            read_failing = (err != ESP_OK);
            ESP_LOGE(TAG, "read %s", read_failing ? esp_err_to_name(err) : "recovered");
        }
        if (err != ESP_OK) {
            continue;
        }

        int64_t now_us = esp_timer_get_time();
        float dt = fminf((float)(now_us - last_us) / US_PER_S, IMU_DT_MAX_S);
        last_us = now_us;
        angle = tilt_filter(angle, &raw, dt, first);
        first = false;

        const imu_sample_t s = {
            .angle_deg = IMU_TILT_INVERT ? -angle : angle,
            .t_ms = (uint32_t)(now_us / US_PER_MS),
        };
        // RTOS[mailbox]: overwrite, the reader only needs the newest sample
        xQueueOverwrite(imu_mailbox, &s);
#if APP_DEBUG_IMU
        imu_debug_log(s.angle_deg, now_us);
#endif
    }
}

void imu_task_start(void)
{
    // RTOS[task]: highest app priority; sampling must not wait behind display flushes or game logic
    BaseType_t ok = xTaskCreatePinnedToCore(imu_task, "imu_task", IMU_TASK_STACK, NULL,
                                            IMU_TASK_PRIO, &s_task, APP_CORE);
    configASSERT(ok == pdPASS);
}
