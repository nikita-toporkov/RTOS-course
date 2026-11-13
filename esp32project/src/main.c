// app_main: create RTOS objects, init the bus, create tasks (Architecture.md §4.1).
#include "app_config.h"
#include "app_ipc.h"
#include "bsp_i2c.h"
#include "buttons.h"
#include "display_task.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "game_task.h"
#include "imu_task.h"
#include "storage.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "TiltPong " APP_VERSION " boot");

    storage_nvs_init();
    app_ipc_init();
    bsp_i2c_init();
    bsp_i2c_scan();

    // One shared GPIO ISR service for the IMU INT pin (M2) and the buttons (M3).
    ESP_ERROR_CHECK(gpio_install_isr_service(0));

    display_task_start();
    imu_task_start();
    buttons_start();
    storage_task_start();
    game_task_start();

    // Returning deletes the app_main task.
}
