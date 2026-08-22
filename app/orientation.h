#ifndef APP_ORIENTATION_H
#define APP_ORIENTATION_H

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Automatic orientation based on the QMI8658 accelerometer.
 *
 * Mapping used for the first hardware test:
 *   +Y -> portrait 0 deg
 *   +X -> landscape 90 deg
 *   -Y -> portrait 180 deg
 *   -X -> landscape 270 deg
 *
 * If the board's physical IMU mounting is rotated, only the mapping in
 * orientation.c needs to be changed; SquareLine files remain untouched.
 */

void app_orientation_init(lv_display_t *display);
void app_orientation_update(void);
void app_orientation_set_auto(bool enabled);
bool app_orientation_get_auto(void);

#ifdef __cplusplus
}
#endif

#endif
