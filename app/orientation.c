#include "orientation.h"

#include <math.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "imu.h"

/*
 * Read the accelerometer at 10 Hz. Rotation only changes after the same
 * orientation has been detected several times in a row. This prevents the
 * display from flickering between orientations around ~45 degrees.
 */
#define ORIENTATION_SAMPLE_MS          100u
#define ORIENTATION_MIN_AXIS_MS2       6.5f
#define ORIENTATION_DOMINANCE_MS2      1.0f
#define ORIENTATION_STABLE_SAMPLES     4u

typedef enum {
    APP_ORIENTATION_0 = 0,
    APP_ORIENTATION_90,
    APP_ORIENTATION_180,
    APP_ORIENTATION_270,
    APP_ORIENTATION_UNKNOWN
} app_orientation_t;

static lv_display_t *s_display = NULL;
static bool s_auto_enabled = true;
static absolute_time_t s_next_sample;

static app_orientation_t s_current = APP_ORIENTATION_UNKNOWN;
static app_orientation_t s_candidate = APP_ORIENTATION_UNKNOWN;
static unsigned int s_candidate_count = 0;

static const char *orientation_name(app_orientation_t orientation)
{
    switch (orientation) {
        case APP_ORIENTATION_0:   return "PORTRAIT 0";
        case APP_ORIENTATION_90:  return "LANDSCAPE 90";
        case APP_ORIENTATION_180: return "PORTRAIT 180";
        case APP_ORIENTATION_270: return "LANDSCAPE 270";
        default:                  return "UNKNOWN";
    }
}

static app_orientation_t detect_orientation(float x, float y)
{
    const float ax = fabsf(x);
    const float ay = fabsf(y);

    /*
     * If the device is nearly flat on a table, Z dominates and neither X nor
     * Y reaches the threshold. Keep the existing screen orientation.
     */
    if (ax < ORIENTATION_MIN_AXIS_MS2 &&
        ay < ORIENTATION_MIN_AXIS_MS2) {
        return APP_ORIENTATION_UNKNOWN;
    }

    /*
     * Require the winning axis to clearly dominate. This creates another
     * dead-zone around diagonal/45-degree positions.
     */
    if (ax > ay + ORIENTATION_DOMINANCE_MS2) {
        return (x >= 0.0f) ? APP_ORIENTATION_90
                           : APP_ORIENTATION_270;
    }

    if (ay > ax + ORIENTATION_DOMINANCE_MS2) {
        return (y >= 0.0f) ? APP_ORIENTATION_0
                           : APP_ORIENTATION_180;
    }

    return APP_ORIENTATION_UNKNOWN;
}

static lv_display_rotation_t to_lvgl_rotation(app_orientation_t orientation)
{
    switch (orientation) {
        case APP_ORIENTATION_90:
            return LV_DISPLAY_ROTATION_90;
        case APP_ORIENTATION_180:
            return LV_DISPLAY_ROTATION_180;
        case APP_ORIENTATION_270:
            return LV_DISPLAY_ROTATION_270;
        case APP_ORIENTATION_0:
        default:
            return LV_DISPLAY_ROTATION_0;
    }
}

static void apply_orientation(app_orientation_t orientation,
                              const float accel[3])
{
    if (s_display == NULL || orientation == APP_ORIENTATION_UNKNOWN) {
        return;
    }

    if (orientation == s_current) {
        return;
    }

    printf("ORIENTATION: %s  acc X=%+.2f Y=%+.2f Z=%+.2f\r\n",
           orientation_name(orientation),
           accel[0], accel[1], accel[2]);

    lv_display_set_rotation(s_display, to_lvgl_rotation(orientation));

    /*
     * Force the current SquareLine screen to recalculate percentage-based
     * positions/sizes against the new logical resolution (450x600 <-> 600x450).
     */
    lv_obj_t *screen = lv_screen_active();
    if (screen != NULL) {
        lv_obj_update_layout(screen);
        lv_obj_invalidate(screen);
    }

    s_current = orientation;
}

void app_orientation_init(lv_display_t *display)
{
    s_display = display;
    s_next_sample = get_absolute_time();
    s_current = APP_ORIENTATION_UNKNOWN;
    s_candidate = APP_ORIENTATION_UNKNOWN;
    s_candidate_count = 0;

    printf("Orientation: AUTO enabled (100 ms sample, 4-sample hysteresis)\r\n");
}

void app_orientation_set_auto(bool enabled)
{
    s_auto_enabled = enabled;

    s_candidate = APP_ORIENTATION_UNKNOWN;
    s_candidate_count = 0;

    printf("Orientation: AUTO %s\r\n", enabled ? "enabled" : "disabled");
}

bool app_orientation_get_auto(void)
{
    return s_auto_enabled;
}

void app_orientation_update(void)
{
    if (!s_auto_enabled || s_display == NULL || !app_imu_is_ready()) {
        return;
    }

    if (!time_reached(s_next_sample)) {
        return;
    }

    s_next_sample = delayed_by_ms(get_absolute_time(), ORIENTATION_SAMPLE_MS);

    float accel[3];
    if (!app_imu_read_accel(accel)) {
        return;
    }

    const app_orientation_t detected =
        detect_orientation(accel[0], accel[1]);

    if (detected == APP_ORIENTATION_UNKNOWN) {
        s_candidate = APP_ORIENTATION_UNKNOWN;
        s_candidate_count = 0;
        return;
    }

    if (detected != s_candidate) {
        s_candidate = detected;
        s_candidate_count = 1;
        return;
    }

    if (s_candidate_count < ORIENTATION_STABLE_SAMPLES) {
        s_candidate_count++;
    }

    if (s_candidate_count >= ORIENTATION_STABLE_SAMPLES) {
        apply_orientation(s_candidate, accel);
        s_candidate_count = 0;
    }
}
