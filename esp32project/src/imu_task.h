#pragma once
// imu_task: MPU-6050 sampling at 100 Hz + complementary filter -> imu_mailbox (Architecture.md §4.2).

// Create the task (prio IMU_TASK_PRIO, pinned to APP_CORE).
// Sets EV_IMU_READY when sampling runs, or EV_IMU_ERROR if the sensor does not answer.
void imu_task_start(void);
