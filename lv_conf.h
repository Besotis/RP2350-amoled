#ifndef LV_CONF_H
#define LV_CONF_H

/*
 * Minimal project-specific LVGL 9.5 configuration.
 * Unspecified LVGL options use LVGL's built-in defaults.
 */

/* RP2350 AMOLED uses RGB565. The byte swap for this panel is selected
 * at runtime in lvgl_port.c with LV_COLOR_FORMAT_RGB565_SWAPPED. */
#define LV_COLOR_DEPTH 16

/* Bare-metal Pico SDK project. */
#define LV_USE_OS LV_OS_NONE

/*
 * Firmware-size optimization:
 * We do not use LVGL's bundled examples, demos, or ThorVG vector renderer.
 */
#define LV_BUILD_EXAMPLES 0
#define LV_BUILD_DEMOS 0
#define LV_USE_THORVG_INTERNAL 0
#define LV_USE_THORVG_EXTERNAL 0

/*
 * Keep the standard Montserrat 14 font available.
 * Enable additional built-in sizes here only when the UI actually uses them,
 * because every enabled font consumes Flash.
 */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_10 1
#define LV_FONT_MONTSERRAT_30 1

#endif /* LV_CONF_H */
