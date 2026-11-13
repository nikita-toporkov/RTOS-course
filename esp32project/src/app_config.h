#pragma once
// All pins, addresses, timings and game constants (Architecture.md §2, §6.3).

#define APP_VERSION "0.1.0"

// ---- Debug switches ----
#define APP_DEBUG_IMU   0
#define APP_DEBUG_STATS 0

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

// ---- M1 bring-up: animated test pattern from app_main (removed when game_task lands in M5) ----
#define APP_DISPLAY_TEST_PATTERN 1
#define TEST_PATTERN_FRAMES      100
#define TEST_PATTERN_PERIOD_MS   50
