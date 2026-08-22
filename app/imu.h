#ifndef APP_IMU_H
#define APP_IMU_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool app_imu_init(void);
bool app_imu_is_ready(void);
bool app_imu_read_accel(float accel_xyz[3]);

#ifdef __cplusplus
}
#endif

#endif
