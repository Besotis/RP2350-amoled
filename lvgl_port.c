#include "lvgl_port.h"

#include <stdint.h>

#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/pio.h"

#include "DEV_Config.h"
#include "qspi_pio.h"
#include "AMOLED_2in41.h"

#define LVGL_DRAW_BUF_LINES 60

static uint8_t draw_buf[
    AMOLED_2IN41_WIDTH * LVGL_DRAW_BUF_LINES * 2
] __attribute__((aligned(4)));

static uint32_t lvgl_tick_get_ms(void)
{
    return to_ms_since_boot(get_absolute_time());
}

static void lvgl_display_flush(
    lv_display_t *display,
    const lv_area_t *area,
    uint8_t *px_map)
{
    const uint32_t width =
        (uint32_t)(area->x2 - area->x1 + 1);

    const uint32_t height =
        (uint32_t)(area->y2 - area->y1 + 1);

    const uint32_t byte_count = width * height * 2u;

    /*
     * LVGL areas use inclusive x2/y2 coordinates.
     * The Waveshare driver expects exclusive Xend/Yend.
     */
    AMOLED_2IN41_SetWindows(
        (uint32_t)area->x1,
        (uint32_t)area->y1,
        (uint32_t)area->x2 + 1u,
        (uint32_t)area->y2 + 1u);

    QSPI_Select(qspi);
    QSPI_Pixel_Write(qspi, 0x2c);

    /*
     * Send the compact LVGL partial buffer directly.
     * RGB565 byte swapping is handled by
     * LV_COLOR_FORMAT_RGB565_SWAPPED below.
     */
    channel_config_set_dreq(
        &c,
        pio_get_dreq(qspi.pio, qspi.sm, true));

    dma_channel_configure(
        dma_tx,
        &c,
        &qspi.pio->txf[qspi.sm],
        px_map,
        byte_count,
        true);

    while (dma_channel_is_busy(dma_tx)) {
        tight_loop_contents();
    }

    QSPI_Deselect(qspi);

    lv_display_flush_ready(display);
}

lv_display_t *lvgl_port_init(void)
{
    lv_tick_set_cb(lvgl_tick_get_ms);

    lv_display_t *display = lv_display_create(
        AMOLED_2IN41_WIDTH,
        AMOLED_2IN41_HEIGHT);

    /*
     * The RM690B0/Waveshare path sends RGB565 MSB-first.
     * LVGL 9.5 can render directly in swapped RGB565 format,
     * avoiding a software byte-swap in every flush.
     */
    lv_display_set_color_format(
        display,
        LV_COLOR_FORMAT_RGB565_SWAPPED);

    lv_display_set_buffers(
        display,
        draw_buf,
        NULL,
        sizeof(draw_buf),
        LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_display_set_flush_cb(
        display,
        lvgl_display_flush);

    return display;
}
