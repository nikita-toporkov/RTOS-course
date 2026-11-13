#pragma once
// SSD1306 128x64 OLED over I2C. Callers must not hold i2c_mutex; the driver takes it per transaction.

#include "esp_err.h"
#include "gfx.h"

// Add the device to the shared bus and send the init sequence (Architecture.md §4.5).
esp_err_t ssd1306_init(void);

// Write a whole frame: column/page window, then 8 page-sized chunks.
// The I2C mutex is taken and released per chunk so the IMU never waits a whole frame.
esp_err_t ssd1306_flush(const gfx_fb_t *fb);
