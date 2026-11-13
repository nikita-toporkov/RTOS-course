// MPU-6050 driver. Register values come from Architecture.md §4.2. Section numbers refer to the
// InvenSense "MPU-6000/6050 Register Map and Descriptions" RM-MPU-6000A-00 Rev 4.2
// (not available offline while writing; cited from memory).
#include "mpu6050.h"

#include "app_config.h"
#include "app_ipc.h"
#include "bsp_i2c.h"

#define REG_SMPLRT_DIV   0x19   // MPU-6050 RM §4.2
#define REG_CONFIG       0x1A   // MPU-6050 RM §4.3
#define REG_GYRO_CONFIG  0x1B   // MPU-6050 RM §4.4
#define REG_ACCEL_CONFIG 0x1C   // MPU-6050 RM §4.5
#define REG_INT_PIN_CFG  0x37   // MPU-6050 RM §4.14
#define REG_INT_ENABLE   0x38   // MPU-6050 RM §4.15
#define REG_ACCEL_XOUT_H 0x3B   // MPU-6050 RM §4.17 (accel), §4.18 (temp), §4.19 (gyro) follow
#define REG_PWR_MGMT_1   0x6B   // MPU-6050 RM §4.28
#define REG_WHO_AM_I     0x75   // MPU-6050 RM §4.32

#define BURST_LEN 14            // 3x accel + temp + 3x gyro, 2 bytes each, big-endian

static i2c_master_dev_handle_t s_dev;

static esp_err_t read_regs(uint8_t reg, uint8_t *buf, size_t len)
{
    // RTOS[mutex]: register-pointer write + read must not interleave with an OLED chunk
    xSemaphoreTake(i2c_mutex, portMAX_DELAY);
    esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, buf, len, I2C_TIMEOUT_MS);
    // RTOS[mutex]: release on every path
    xSemaphoreGive(i2c_mutex);
    return err;
}

static esp_err_t write_reg(uint8_t reg, uint8_t val)
{
    const uint8_t buf[2] = {reg, val};
    // RTOS[mutex]: one transaction on the shared bus
    xSemaphoreTake(i2c_mutex, portMAX_DELAY);
    esp_err_t err = i2c_master_transmit(s_dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
    // RTOS[mutex]: release on every path
    xSemaphoreGive(i2c_mutex);
    return err;
}

esp_err_t mpu6050_who_am_i(uint8_t *id)
{
    if (s_dev == NULL) {
        const i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = IMU_ADDR,
            .scl_speed_hz = I2C_FREQ_HZ,
        };
        esp_err_t err = i2c_master_bus_add_device(bsp_i2c_bus(), &cfg, &s_dev);
        if (err != ESP_OK) {
            return err;
        }
    }
    return read_regs(REG_WHO_AM_I, id, 1);
}

esp_err_t mpu6050_init(void)
{
    static const uint8_t seq[][2] = {
        {REG_PWR_MGMT_1, 0x01},   // wake (SLEEP=0), clock = PLL on gyro X   MPU-6050 RM §4.28
        {REG_CONFIG, 0x03},       // DLPF_CFG=3: ~44 Hz, gyro rate 1 kHz      MPU-6050 RM §4.3
        {REG_SMPLRT_DIV, 9},      // 1 kHz / (1 + 9) = 100 Hz                 MPU-6050 RM §4.2
        {REG_GYRO_CONFIG, 0x00},  // FS_SEL=0: ±250 °/s, 131 LSB/(°/s)        MPU-6050 RM §4.4
        {REG_ACCEL_CONFIG, 0x00}, // AFS_SEL=0: ±2 g, 16384 LSB/g             MPU-6050 RM §4.5
        {REG_INT_PIN_CFG, 0x00},  // active high, push-pull, 50 us pulse      MPU-6050 RM §4.14
        {REG_INT_ENABLE, 0x01},   // DATA_RDY_EN                              MPU-6050 RM §4.15
    };
    for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
        esp_err_t err = write_reg(seq[i][0], seq[i][1]);
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}

esp_err_t mpu6050_read_raw(mpu6050_raw_t *out)
{
    uint8_t b[BURST_LEN];
    esp_err_t err = read_regs(REG_ACCEL_XOUT_H, b, sizeof(b));
    if (err != ESP_OK) {
        return err;
    }
    out->ax = (int16_t)((b[0] << 8) | b[1]);
    out->ay = (int16_t)((b[2] << 8) | b[3]);
    out->az = (int16_t)((b[4] << 8) | b[5]);
    out->temp = (int16_t)((b[6] << 8) | b[7]);
    out->gx = (int16_t)((b[8] << 8) | b[9]);
    out->gy = (int16_t)((b[10] << 8) | b[11]);
    out->gz = (int16_t)((b[12] << 8) | b[13]);
    return ESP_OK;
}
