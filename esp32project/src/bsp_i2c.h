#pragma once
// Shared I2C master bus (OLED + MPU-6050). Uses the ESP-IDF >= 5.2 `driver/i2c_master.h` API.

#include "driver/i2c_master.h"

// Create the bus. Call once from app_main after app_ipc_init().
void bsp_i2c_init(void);

// Log every responding address in I2C_SCAN_ADDR_MIN..MAX (bring-up aid).
void bsp_i2c_scan(void);

// Bus handle for drivers that add their own device handles.
i2c_master_bus_handle_t bsp_i2c_bus(void);
