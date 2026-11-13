#pragma once
// MPU-6050 register driver over the shared I2C bus. Each call takes i2c_mutex itself.

#include <stdint.h>

#include "esp_err.h"

typedef struct {
    int16_t ax, ay, az;   // accelerometer, 16384 LSB/g at ±2 g
    int16_t temp;
    int16_t gx, gy, gz;   // gyroscope, IMU_GYRO_LSB_PER_DPS
} mpu6050_raw_t;

// Add the device to the bus and read WHO_AM_I. An error means NACK: the sensor is absent.
esp_err_t mpu6050_who_am_i(uint8_t *id);

// Wake the sensor and configure 100 Hz sampling, ±2 g, ±250 °/s and the data-ready interrupt.
esp_err_t mpu6050_init(void);

// Burst-read accel, temp and gyro (14 bytes from ACCEL_XOUT_H) in one transaction.
esp_err_t mpu6050_read_raw(mpu6050_raw_t *out);
