#include "imu.h"

#include <stdio.h>

#include "QMI8658.h"

static bool s_imu_ready = false;

bool app_imu_init(void)
{
    s_imu_ready = (QMI8658_init() != 0);

    if (s_imu_ready) {
        printf("IMU: QMI8658 ready\r\n");
    }
    else {
        printf("IMU: QMI8658 init FAILED\r\n");
    }

    return s_imu_ready;
}

bool app_imu_is_ready(void)
{
    return s_imu_ready;
}

bool app_imu_read_accel(float accel_xyz[3])
{
    if (!s_imu_ready || accel_xyz == NULL) {
        return false;
    }

    QMI8658_read_acc_xyz(accel_xyz);
    return true;
}
