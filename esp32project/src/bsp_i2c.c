// Framework is ESP-IDF 6.0.1 (>= 5.2): new `driver/i2c_master.h` API only, never the legacy `driver/i2c.h`.
#include "bsp_i2c.h"

#include "app_config.h"
#include "app_ipc.h"
#include "esp_err.h"
#include "esp_log.h"

static const char *TAG = "i2c";

static i2c_master_bus_handle_t s_bus;

void bsp_i2c_init(void)
{
    const i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_PORT,
        .sda_io_num = I2C_SDA_GPIO,
        .scl_io_num = I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        // Modules have their own pull-ups; internal ones help as a backup (Architecture.md §2).
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &s_bus));
}

void bsp_i2c_scan(void)
{
    // RTOS[mutex]: the scan is a run of transactions; keep other bus users out until it is done
    xSemaphoreTake(i2c_mutex, portMAX_DELAY);
    for (uint16_t addr = I2C_SCAN_ADDR_MIN; addr <= I2C_SCAN_ADDR_MAX; addr++) {
        if (i2c_master_probe(s_bus, addr, I2C_TIMEOUT_MS) == ESP_OK) {
            ESP_LOGI(TAG, "found 0x%02X", addr);
        }
    }
    // RTOS[mutex]: release on the only exit path
    xSemaphoreGive(i2c_mutex);
}

i2c_master_bus_handle_t bsp_i2c_bus(void)
{
    return s_bus;
}
