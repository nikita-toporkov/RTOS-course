// SSD1306 driver. Command values come from Architecture.md §4.5. Section numbers refer to the
// Solomon Systech SSD1306 datasheet Rev 1.1 (not available offline while writing; cited from memory).
#include "ssd1306.h"

#include <string.h>

#include "app_config.h"
#include "app_ipc.h"
#include "bsp_i2c.h"

// SSD1306 DS §8.1.5.2: control byte after the address. Co=0, D/C#=0 -> command stream; D/C#=1 -> data stream.
#define SSD1306_CTRL_CMD  0x00
#define SSD1306_CTRL_DATA 0x40

static i2c_master_dev_handle_t s_dev;
static uint8_t s_tx[1 + OLED_WIDTH];   // control byte + one page; only display_task uses it

static const uint8_t s_init_cmds[] = {
    SSD1306_CTRL_CMD,
    0xAE,       // display off                         SSD1306 DS §10.1.12
    0xD5, 0x80, // clock divide / osc freq (reset)     SSD1306 DS §10.1.16
    0xA8, 0x3F, // multiplex ratio = 64                SSD1306 DS §10.1.11
    0xD3, 0x00, // display offset = 0                  SSD1306 DS §10.1.15
    0x40,       // display start line = 0              SSD1306 DS §10.1.6
    0x8D, 0x14, // charge pump on                      SSD1306 DS charge pump app note (Table 2)
    0x20, 0x00, // horizontal addressing mode          SSD1306 DS §10.1.3
    0xA1,       // segment remap: col 127 -> SEG0      SSD1306 DS §10.1.8
    0xC8,       // COM scan remapped (top -> bottom)   SSD1306 DS §10.1.14
    0xDA, 0x12, // COM pins: alternative, no remap     SSD1306 DS §10.1.18
    0x81, 0xCF, // contrast                            SSD1306 DS §10.1.7
    0xD9, 0xF1, // pre-charge period                   SSD1306 DS §10.1.17
    0xDB, 0x40, // VCOMH deselect level                SSD1306 DS §10.1.19
    0xA4,       // display follows RAM                 SSD1306 DS §10.1.9
    0xA6,       // normal (not inverted)               SSD1306 DS §10.1.10
    0xAF,       // display on                          SSD1306 DS §10.1.12
};

// Whole frame window, so horizontal mode auto-wraps through all 1024 bytes.
static const uint8_t s_window_cmds[] = {
    SSD1306_CTRL_CMD,
    0x21, 0, OLED_WIDTH - 1,   // column address 0..127   SSD1306 DS §10.1.4
    0x22, 0, OLED_PAGES - 1,   // page address 0..7       SSD1306 DS §10.1.5
};

static esp_err_t ssd1306_send_locked(const uint8_t *buf, size_t len)
{
    // RTOS[mutex]: one I2C transaction at a time on the shared bus
    xSemaphoreTake(i2c_mutex, portMAX_DELAY);
    esp_err_t err = i2c_master_transmit(s_dev, buf, len, I2C_TIMEOUT_MS);
    // RTOS[mutex]: release immediately, also on error, so the IMU is never locked out
    xSemaphoreGive(i2c_mutex);
    return err;
}

esp_err_t ssd1306_init(void)
{
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_ADDR,
        .scl_speed_hz = I2C_FREQ_HZ,
    };
    esp_err_t err = i2c_master_bus_add_device(bsp_i2c_bus(), &cfg, &s_dev);
    if (err != ESP_OK) {
        return err;
    }
    return ssd1306_send_locked(s_init_cmds, sizeof(s_init_cmds));
}

esp_err_t ssd1306_flush(const gfx_fb_t *fb)
{
    esp_err_t err = ssd1306_send_locked(s_window_cmds, sizeof(s_window_cmds));
    s_tx[0] = SSD1306_CTRL_DATA;
    for (int p = 0; p < OLED_PAGES && err == ESP_OK; p++) {
        memcpy(&s_tx[1], fb->page[p], OLED_WIDTH);
        // Mutex per chunk (~3 ms at 400 kHz) instead of per frame (~25 ms).
        err = ssd1306_send_locked(s_tx, sizeof(s_tx));
    }
    return err;
}
