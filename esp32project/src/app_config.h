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
