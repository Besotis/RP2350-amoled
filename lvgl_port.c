#include "lvgl_port.h"

#include <stdint.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"

#include "DEV_Config.h"
#include "qspi_pio.h"
#include "AMOLED_2in41.h"
#include "FT6336U.h"
#include "rp_pico_alloc.h"

/*
 * LVGL 9.5 partial refresh test
 *
 * - one full-screen-sized draw buffer in PSRAM
 * - LV_DISPLAY_RENDER_MODE_PARTIAL
 * - X dirty area aligned to 2 pixels
 * - Y dirty area aligned to 2 pixels
 * - one DMA transfer per dirty region
 * - original Waveshare qspi_pio.c
 */

#define DRAW_BUF_BYTES \
    ((size_t)AMOLED_2IN41_WIDTH * (size_t)AMOLED_2IN41_HEIGHT * 2u)

#define X_ALIGN 2
#define Y_ALIGN 2

static lv_display_t *s_display = NULL;
static uint8_t *s_draw_buf = NULL;

static uint32_t lvgl_tick_get_ms(void)
{
    return to_ms_since_boot(get_absolute_time());
}

static void lvgl_align_invalidate_cb(lv_event_t *e)
{
    lv_area_t *area = lv_event_get_param(e);

    if (area == NULL) {
        return;
    }

    int32_t x1 = area->x1;
    int32_t x2 = area->x2;
    int32_t y1 = area->y1;
    int32_t y2 = area->y2;

    /* Round starts down to 2-pixel boundaries. */
    x1 = (x1 / X_ALIGN) * X_ALIGN;
    y1 = (y1 / Y_ALIGN) * Y_ALIGN;

    /*
     * Round inclusive ends up so (end + 1) lands on a 2-pixel boundary.
     */
    x2 = (((x2 + 1 + X_ALIGN - 1) / X_ALIGN) * X_ALIGN) - 1;
    y2 = (((y2 + 1 + Y_ALIGN - 1) / Y_ALIGN) * Y_ALIGN) - 1;

    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;

    if (x2 >= AMOLED_2IN41_WIDTH)
        x2 = AMOLED_2IN41_WIDTH - 1;

    if (y2 >= AMOLED_2IN41_HEIGHT)
        y2 = AMOLED_2IN41_HEIGHT - 1;

    area->x1 = x1;
    area->x2 = x2;
    area->y1 = y1;
    area->y2 = y2;
}

static void lvgl_dma_handler(void)
{
    if (!dma_channel_get_irq0_status(dma_tx)) {
        return;
    }

    dma_channel_acknowledge_irq0(dma_tx);

    QSPI_Deselect(qspi);

    if (s_display != NULL) {
        lv_display_flush_ready(s_display);
    }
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

    const uint32_t byte_count =
        width * height * 2u;

    AMOLED_2IN41_SetWindows(
        (uint32_t)area->x1,
        (uint32_t)area->y1,
        (uint32_t)area->x2 + 1u,
        (uint32_t)area->y2 + 1u);

    QSPI_Select(qspi);
    QSPI_Pixel_Write(qspi, 0x2c);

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

    (void)display;
}

static void lvgl_touch_read(
    lv_indev_t *indev,
    lv_indev_data_t *data)
{
    (void)indev;

    FT6336U_Get_Point();

    if (FT6336U.touch_num > 0) {
        int32_t x = (int32_t)FT6336U.touch1_x;
        int32_t y = (int32_t)FT6336U.touch1_y;

        if (x < 0) x = 0;
        if (y < 0) y = 0;

        if (x >= AMOLED_2IN41_WIDTH)
            x = AMOLED_2IN41_WIDTH - 1;

        if (y >= AMOLED_2IN41_HEIGHT)
            y = AMOLED_2IN41_HEIGHT - 1;

        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    }
    else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

lv_display_t *lvgl_port_init(void)
{
    lv_tick_set_cb(lvgl_tick_get_ms);

    s_draw_buf =
        (uint8_t *)rp_mem_malloc(DRAW_BUF_BYTES);

    if (s_draw_buf == NULL) {
        printf(
            "ERROR: unable to allocate %u byte LVGL draw buffer in PSRAM\r\n",
            (unsigned)DRAW_BUF_BYTES);
        return NULL;
    }

    printf(
        "LVGL PARTIAL X2/Y2 buffer: %u bytes PSRAM @ %p\r\n",
        (unsigned)DRAW_BUF_BYTES,
        (void *)s_draw_buf);

    s_display = lv_display_create(
        AMOLED_2IN41_WIDTH,
        AMOLED_2IN41_HEIGHT);

    if (s_display == NULL) {
        printf("ERROR: lv_display_create failed\r\n");
        return NULL;
    }

    lv_display_set_color_format(
        s_display,
        LV_COLOR_FORMAT_RGB565_SWAPPED);

    lv_display_set_buffers(
        s_display,
        s_draw_buf,
        NULL,
        DRAW_BUF_BYTES,
        LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_display_set_flush_cb(
        s_display,
        lvgl_display_flush);

    lv_display_add_event_cb(
        s_display,
        lvgl_align_invalidate_cb,
        LV_EVENT_INVALIDATE_AREA,
        NULL);

    dma_channel_set_irq0_enabled(
        dma_tx,
        true);

    irq_set_exclusive_handler(
        DMA_IRQ_0,
        lvgl_dma_handler);

    irq_set_enabled(
        DMA_IRQ_0,
        true);

    lv_indev_t *touch = lv_indev_create();

    lv_indev_set_type(
        touch,
        LV_INDEV_TYPE_POINTER);

    lv_indev_set_display(
        touch,
        s_display);

    lv_indev_set_read_cb(
        touch,
        lvgl_touch_read);

    return s_display;
}
