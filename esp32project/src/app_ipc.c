#include "app_ipc.h"

SemaphoreHandle_t i2c_mutex;

void app_ipc_init(void)
{
    // RTOS[mutex]: guards multi-transaction sequences on the shared I2C bus; mutex (not binary sem) for priority inheritance
    i2c_mutex = xSemaphoreCreateMutex();
    configASSERT(i2c_mutex);
}
