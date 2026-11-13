// app_main: create RTOS objects, init the bus, create tasks (Architecture.md §4.1).
#include "app_config.h"
#include "app_ipc.h"
#include "bsp_i2c.h"
#include "esp_log.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "TiltPong " APP_VERSION " boot");

    app_ipc_init();
    bsp_i2c_init();
    bsp_i2c_scan();

    // Tasks are created here from M1 onwards. Returning deletes the app_main task.
}
