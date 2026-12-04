#pragma once
// All pins, addresses, timings and game constants (Architecture.md §2, §6.3).

#define APP_VERSION "0.1.0"

// ---- Debug switches ----
#define APP_DEBUG_IMU   0   // 1 = log angle (max 5/s) + IMU rate (1/s); was on for M2 bring-up
#define APP_DEBUG_STATS 1   // 1 = every STATS_PERIOD_MS log each task's stack high-water mark

// ---- I2C bus (Architecture.md §2) ----
#define I2C_PORT          0     // I2C_NUM_0
#define I2C_SDA_GPIO      8
#define I2C_SCL_GPIO      9
#define I2C_FREQ_HZ       400000
#define I2C_TIMEOUT_MS    50
#define I2C_SCAN_ADDR_MIN 0x08
#define I2C_SCAN_ADDR_MAX 0x77

// ---- Device addresses ----
#define OLED_ADDR 0x3C
#define IMU_ADDR  0x68

// ---- Cores (Architecture.md §1) ----
#define APP_CORE 1   // all app tasks pinned here

// ---- OLED geometry (SSD1306 128x64, Architecture.md §4.5) ----
#define OLED_WIDTH  128
#define OLED_HEIGHT 64
#define OLED_PAGES  (OLED_HEIGHT / 8)   // 8 vertical pixels per page byte

// ---- Frame buffer pool (Architecture.md §5) ----
#define FRAME_BUF_COUNT 2

// ---- display_task (Architecture.md §4) ----
#define DISPLAY_TASK_PRIO  3
#define DISPLAY_TASK_STACK 3072

// ---- Startup ----
#define APP_READY_TIMEOUT_MS 2000   // wait for READY bits (Architecture.md §4.1)


// ---- imu_task (Architecture.md §4, §4.2) ----
#define IMU_TASK_PRIO          6
#define IMU_TASK_STACK         3072
#define IMU_INT_GPIO           6
#define CONFIG_IMU_USE_INT     0      // 0 = INT not wired (current hardware): poll with vTaskDelayUntil
#define IMU_PERIOD_MS          10     // 100 Hz (MPU sample rate; also the polling period)
#define IMU_NOTIFY_TIMEOUT_MS  50     // no data-ready pulse for this long -> log and continue
#define IMU_GYRO_LSB_PER_DPS   131.0f // GYRO_CONFIG FS_SEL=0 (±250 °/s)
#define IMU_FILTER_ALPHA       0.98f  // complementary filter: weight of the integrated gyro
#define IMU_DT_MAX_S           0.1f   // clamp dt after a stall so one sample can't jump the angle
#define IMU_DEBUG_LOG_MS       200    // APP_DEBUG_IMU angle line: max 5 per second

// Tilt axis: which accelerometer axis sees gravity when the sensor is tilted (Architecture.md §9).
#define IMU_AXIS_X       0
#define IMU_AXIS_Y       1
#define IMU_TILT_AXIS    IMU_AXIS_X
#define IMU_TILT_INVERT  0
#define TILT_MAX_DEG     25.0f        // ±range mapped to paddle top..bottom (Architecture.md §6.3)

// ---- Buttons + button_task (Architecture.md §2, §4.3) ----
#define BTN_A_GPIO          5      // left soft key, to GND, active LOW (swapped vs §2: human wiring, 2026-11-13)
#define BTN_B_GPIO          4      // right soft key, to GND, active LOW (swapped vs §2)
#define BTN_DEBOUNCE_MS     20     // wait after the edge, then re-read the level
#define BTN_LOCKOUT_MS      200    // min time between two accepted presses of the same button
#define BTN_ISR_QUEUE_LEN   8
#define UI_EVENT_QUEUE_LEN  8
#define BUTTON_TASK_PRIO    5
#define BUTTON_TASK_STACK   2048

// ---- Gameplay (Architecture.md §6.3); used by pure game.c, so plain numbers only ----
#define FIELD_X_MIN          0
#define FIELD_X_MAX          127      // right wall line is drawn at this x
#define FIELD_Y_MIN          9        // below the HUD row (y 0..7) and separator (y 8)
#define FIELD_Y_MAX          63
#define PADDLE_X             2
#define PADDLE_W             2
#define PADDLE_H             14
#define BALL_SIZE            2
#define PADDLE_SMOOTH        0.5f     // y += k * (target - y) per tick
#define SERVE_ANGLE_MAX_DEG  30.0f    // serve: random within ±this, toward the right wall
#define BOUNCE_ANGLE_MAX_DEG 60.0f    // paddle hit offset -1..1 -> ±this
#define BALL_SPEED_START     1.6f     // px per tick
#define BALL_SPEED_GAIN      1.06f    // per successful return
#define BALL_SPEED_MAX       4.0f     // px per tick
#define GAME_RNG_DEFAULT_SEED 0x2545F491u  // xorshift state must be non-zero

// ---- game_task + timers (Architecture.md §4, §4.4, §5, §6.1) ----
#define GAME_TASK_PRIO        4
#define GAME_TASK_STACK       4096
#define GAME_TICK_MS          20      // 50 Hz physics + render
#define READY_MS              1500    // "3..2..1" countdown before PLAYING
#define READY_COUNT_FROM      3
#define NEUTRAL_SAMPLES       10      // neutral angle = mean of the last N samples in READY
#define BLINK_PERIOD_MS       500     // blink_timer, auto-reload, toggles EV_BLINK
#define INPUT_LOCK_MS         600     // input_lock_timer, one-shot, sets EV_INPUT_ENABLED
#define SPLASH_BALL_VX        1.5f    // px per tick, BOOT_SPLASH animation
#define SPLASH_BALL_VY        1.0f

// ---- storage_task + NVS (Architecture.md §4, §4.6, §5) ----
#define STORAGE_TASK_PRIO    1
#define STORAGE_TASK_STACK   3072
#define STORAGE_QUEUE_LEN    2
#define NVS_NAMESPACE        "pong"
#define NVS_KEY_HISCORE      "hiscore"

// ---- APP_DEBUG_STATS (Architecture.md §5 debug aid) ----
#define STATS_PERIOD_MS  5000   // stats_timer, auto-reload
#define STATS_MAX_TASKS  20     // static snapshot array size (no malloc); IDF runs ~10 tasks here
