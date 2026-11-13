#pragma once
// Single place for all RTOS object handles and message types (Architecture.md §5).

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

extern SemaphoreHandle_t i2c_mutex;

// Create every RTOS object. Called once from app_main before any task starts.
void app_ipc_init(void);
