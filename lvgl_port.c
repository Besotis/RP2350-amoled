#include "lvgl_port.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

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
 * LVGL 9.5 display port
 *
 * - one full-screen-sized LVGL draw buffer in PSRAM
 * - one full-screen-sized rotation scratch buffer in PSRAM
 * - LV_DISPLAY_RENDER_MODE_PARTIAL
 * - dirty area aligned to 2 pixels on both logical X and Y
 * - 16x16 tiled RGB565 software rotation for 90/180/270 degrees
 * - one DMA transfer per physical dirty region
 * - original Waveshare qspi_pio.c
 *
 * Important:
 * lv_display_set_rotation() changes LVGL's logical resolution and touch
 * coordinates, but does not physically rotate the pixel buffer. Therefore
 * flush_cb rotates the dirty buffer before sending it to the AMOLED.
 */

#define DRAW_BUF_BYTES \
    ((size_t)AMOLED_2IN41_WIDTH * (size_t)AMOLED_2IN41_HEIGHT * 2u)

/*
 * Software-rotation scratch space.
 * 64 KiB is enough for typical partial redraws in one pass; larger dirty
 * regions are split into horizontal chunks and rotated/sent sequentially.
 */
#define ROTATE_BUF_BYTES (256u * 1024u)

#define X_ALIGN 2
#define Y_ALIGN 2

/*
 * RM690B0 Tearing Effect synchronization.
 * Waveshare RP2350-Touch-AMOLED-2.41 schematic connects OLED_TE to GPIO16.
 */
#define OLED_TE_GPIO 16u
#define TE_WAIT_TIMEOUT_US 25000u

static bool s_te_enabled = false;

static lv_display_t *s_display = NULL;
static uint8_t *s_draw_buf = NULL;
static uint8_t *s_rotate_buf = NULL;

/*
 * DMA IRQ is enabled globally, but intermediate rotation chunks must NOT tell
 * LVGL that the whole flush has finished. Only the final DMA of a flush calls
 * lv_display_flush_ready().
 */
static volatile bool s_dma_flush_ready_on_complete = false;


static uint32_t lvgl_tick_get_ms(void)
{
    return to_ms_since_boot(get_absolute_time());
}

static void lvgl_align_invalidate_cb(lv_event_t *e)
{
    lv_area_t *area = lv_event_get_param(e);

    if (area == NULL || s_display == NULL) {
        return;
    }

    int32_t x1 = area->x1;
    int32_t x2 = area->x2;
    int32_t y1 = area->y1;
    int32_t y2 = area->y2;

    /*
     * Use LOGICAL resolution here.
     * At 0/180 deg it is 450x600.
     * At 90/270 deg it is 600x450.
     */
    const int32_t logical_w =
        (int32_t)lv_display_get_horizontal_resolution(s_display);

    const int32_t logical_h =
        (int32_t)lv_display_get_vertical_resolution(s_display);

    /* Round starts down to 2-pixel boundaries. */
    x1 = (x1 / X_ALIGN) * X_ALIGN;
    y1 = (y1 / Y_ALIGN) * Y_ALIGN;

    /* Round inclusive ends up to 2-pixel boundaries. */
    x2 = (((x2 + 1 + X_ALIGN - 1) / X_ALIGN) * X_ALIGN) - 1;
    y2 = (((y2 + 1 + Y_ALIGN - 1) / Y_ALIGN) * Y_ALIGN) - 1;

    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;

    if (x2 >= logical_w)
        x2 = logical_w - 1;

    if (y2 >= logical_h)
        y2 = logical_h - 1;

    area->x1 = x1;
    area->x2 = x2;
    area->y1 = y1;
    area->y2 = y2;
}


/*
 * Fast RGB565-only rotation helpers.
 * Specialized for this tightly-packed 16-bit display path.
 */
#define ROTATE_TILE_SIZE 16

/*
 * 16x16 tiled RGB565 rotation.
 *
 * A small tile is first copied from PSRAM into SRAM on the stack.  The
 * transposed result is then written back to PSRAM in contiguous destination
 * runs.  This avoids the large-stride PSRAM writes of the simple rotator.
 *
 * Local tile storage: 16 * 16 * 2 = 512 bytes SRAM.
 */
static void rotate_rgb565_90(
    const uint16_t *src,
    uint16_t *dst,
    int32_t src_w,
    int32_t src_h)
{
    uint16_t tile[ROTATE_TILE_SIZE * ROTATE_TILE_SIZE];

    for (int32_t y0 = 0; y0 < src_h; y0 += ROTATE_TILE_SIZE) {
        const int32_t tile_h =
            ((y0 + ROTATE_TILE_SIZE) <= src_h)
                ? ROTATE_TILE_SIZE
                : (src_h - y0);

        for (int32_t x0 = 0; x0 < src_w; x0 += ROTATE_TILE_SIZE) {
            const int32_t tile_w =
                ((x0 + ROTATE_TILE_SIZE) <= src_w)
                    ? ROTATE_TILE_SIZE
                    : (src_w - x0);

            /* PSRAM -> SRAM, contiguous source rows. */
            for (int32_t ty = 0; ty < tile_h; ty++) {
                const uint16_t *s =
                    src +
                    (size_t)(y0 + ty) * (size_t)src_w +
                    (size_t)x0;

                uint16_t *t =
                    tile +
                    (size_t)ty * ROTATE_TILE_SIZE;

                for (int32_t tx = 0; tx < tile_w; tx++) {
                    t[tx] = s[tx];
                }
            }

            /*
             * Preserve the exact mapping of the previously working 90-degree
             * helper:
             *
             * dst row = x
             * dst col = src_h - 1 - y
             *
             * Iterate source Y backwards so each destination write is a
             * contiguous forward run in PSRAM.
             */
            const int32_t dst_col0 =
                src_h - y0 - tile_h;

            for (int32_t tx = 0; tx < tile_w; tx++) {
                uint16_t *d =
                    dst +
                    (size_t)(x0 + tx) * (size_t)src_h +
                    (size_t)dst_col0;

                for (int32_t j = 0; j < tile_h; j++) {
                    const int32_t ty =
                        tile_h - 1 - j;

                    d[j] =
                        tile[
                            (size_t)ty * ROTATE_TILE_SIZE +
                            (size_t)tx];
                }
            }
        }
    }
}

static void rotate_rgb565_180(
    const uint16_t *src,
    uint16_t *dst,
    int32_t src_w,
    int32_t src_h)
{
    const size_t count =
        (size_t)src_w * (size_t)src_h;

    /*
     * 180 degrees is already naturally linear. Keep the simple loop because
     * tiling provides no useful memory-locality advantage here.
     */
    for (size_t i = 0; i < count; i++) {
        dst[count - 1u - i] = src[i];
    }
}

static void rotate_rgb565_270(
    const uint16_t *src,
    uint16_t *dst,
    int32_t src_w,
    int32_t src_h)
{
    uint16_t tile[ROTATE_TILE_SIZE * ROTATE_TILE_SIZE];

    for (int32_t y0 = 0; y0 < src_h; y0 += ROTATE_TILE_SIZE) {
        const int32_t tile_h =
            ((y0 + ROTATE_TILE_SIZE) <= src_h)
                ? ROTATE_TILE_SIZE
                : (src_h - y0);

        for (int32_t x0 = 0; x0 < src_w; x0 += ROTATE_TILE_SIZE) {
            const int32_t tile_w =
                ((x0 + ROTATE_TILE_SIZE) <= src_w)
                    ? ROTATE_TILE_SIZE
                    : (src_w - x0);

            /* PSRAM -> SRAM, contiguous source rows. */
            for (int32_t ty = 0; ty < tile_h; ty++) {
                const uint16_t *s =
                    src +
                    (size_t)(y0 + ty) * (size_t)src_w +
                    (size_t)x0;

                uint16_t *t =
                    tile +
                    (size_t)ty * ROTATE_TILE_SIZE;

                for (int32_t tx = 0; tx < tile_w; tx++) {
                    t[tx] = s[tx];
                }
            }

            /*
             * Preserve the exact mapping of the previously working
             * 270-degree helper:
             *
             * dst row = src_w - 1 - x
             * dst col = y
             *
             * Each destination write is one contiguous PSRAM run.
             */
            for (int32_t tx = 0; tx < tile_w; tx++) {
                const int32_t dst_row =
                    src_w - 1 - (x0 + tx);

                uint16_t *d =
                    dst +
                    (size_t)dst_row * (size_t)src_h +
                    (size_t)y0;

                for (int32_t ty = 0; ty < tile_h; ty++) {
                    d[ty] =
                        tile[
                            (size_t)ty * ROTATE_TILE_SIZE +
                            (size_t)tx];
                }
            }
        }
    }
}

static void rotate_rgb565_fast(
    const uint8_t *src,
    uint8_t *dst,
    int32_t src_w,
    int32_t src_h,
    lv_display_rotation_t rotation)
{
    const uint16_t *src16 = (const uint16_t *)src;
    uint16_t *dst16 = (uint16_t *)dst;

    switch (rotation) {
        case LV_DISPLAY_ROTATION_90:
            /*
             * lv_display_rotate_area() maps the dirty rectangle into physical
             * panel coordinates, so the pixel buffer must be rotated in the
             * opposite direction to match the physical window.
             */
            rotate_rgb565_270(src16, dst16, src_w, src_h);
            break;

        case LV_DISPLAY_ROTATION_180:
            rotate_rgb565_180(src16, dst16, src_w, src_h);
            break;

        case LV_DISPLAY_ROTATION_270:
            rotate_rgb565_90(src16, dst16, src_w, src_h);
            break;

        case LV_DISPLAY_ROTATION_0:
        default:
            memcpy(
                dst16,
                src16,
                (size_t)src_w * (size_t)src_h * sizeof(uint16_t));
            break;
    }
}


static void lvgl_te_init(void)
{
    gpio_init(OLED_TE_GPIO);
    gpio_set_dir(OLED_TE_GPIO, GPIO_IN);
    gpio_disable_pulls(OLED_TE_GPIO);

    /*
     * RM690B0 DCS 0x35 = Tearing Effect Line ON.
     *
     * Keep this first experiment minimal: use the controller's default TE
     * mode and only synchronize the beginning of each LVGL flush.
     */
    QSPI_Select(qspi);
    QSPI_Pixel_Write(qspi, 0x35);
    QSPI_Deselect(qspi);

    s_te_enabled = true;
}

/*
 * Wait for a fresh TE rising edge, but never allow a missing/misconfigured TE
 * signal to freeze the GUI. At 60 Hz a frame is ~16.7 ms, so 25 ms is enough
 * to catch a normal edge while still providing a safe fallback.
 */
static void lvgl_wait_for_te(void)
{
    if (!s_te_enabled) {
        return;
    }

    const uint64_t start_us = time_us_64();

    /* First get out of an already-active TE pulse. */
    while (gpio_get(OLED_TE_GPIO)) {
        if ((time_us_64() - start_us) >= TE_WAIT_TIMEOUT_US) {
            return;
        }
        tight_loop_contents();
    }

    /* Then wait for the next rising edge. */
    while (!gpio_get(OLED_TE_GPIO)) {
        if ((time_us_64() - start_us) >= TE_WAIT_TIMEOUT_US) {
            return;
        }
        tight_loop_contents();
    }
}


static void lvgl_dma_handler(void)
{
    if (!dma_channel_get_irq0_status(dma_tx)) {
        return;
    }

    dma_channel_acknowledge_irq0(dma_tx);

    QSPI_Deselect(qspi);

    if (s_dma_flush_ready_on_complete) {
        s_dma_flush_ready_on_complete = false;

        if (s_display != NULL) {
            lv_display_flush_ready(s_display);
        }
    }
}

static void lvgl_start_dma(
    const uint8_t *buffer,
    uint32_t byte_count,
    bool final_chunk)
{
    s_dma_flush_ready_on_complete = final_chunk;

    channel_config_set_dreq(
        &c,
        pio_get_dreq(qspi.pio, qspi.sm, true));

    dma_channel_configure(
        dma_tx,
        &c,
        &qspi.pio->txf[qspi.sm],
        buffer,
        byte_count,
        true);
}

static void lvgl_display_flush(
    lv_display_t *display,
    const lv_area_t *area,
    uint8_t *px_map)
{
    const lv_display_rotation_t rotation =
        lv_display_get_rotation(display);

    const int32_t src_w =
        area->x2 - area->x1 + 1;

    const int32_t src_h =
        area->y2 - area->y1 + 1;

    /*
     * Rotation 0 needs no scratch buffer and remains the fastest path:
     * one exact dirty rectangle -> one asynchronous DMA.
     */
    if (rotation == LV_DISPLAY_ROTATION_0) {
        const uint32_t byte_count =
            (uint32_t)src_w * (uint32_t)src_h * 2u;

        AMOLED_2IN41_SetWindows(
            (uint32_t)area->x1,
            (uint32_t)area->y1,
            (uint32_t)area->x2 + 1u,
            (uint32_t)area->y2 + 1u);

        lvgl_wait_for_te();

        QSPI_Select(qspi);
        QSPI_Pixel_Write(qspi, 0x2c);

        lvgl_start_dma(px_map, byte_count, true);
        return;
    }

    /*
     * For 90/180/270 degree software rotation, split a large dirty rectangle
     * into full-width horizontal source chunks. Each source chunk is contiguous
     * inside LVGL's PARTIAL buffer, which keeps the rotation and DMA path simple.
     *
     * Keep chunk height even where possible because the display path is known
     * to be stable with 2-pixel X/Y dirty-area alignment.
     */
    const uint32_t bytes_per_source_row =
        (uint32_t)src_w * 2u;

    uint32_t max_chunk_rows =
        ROTATE_BUF_BYTES / bytes_per_source_row;

    if (max_chunk_rows == 0u) {
        /*
         * Impossible with this 450x600 RGB565 display and 64 KiB scratch, but
         * fail safely rather than overflow the scratch buffer.
         */
        printf("ERROR: rotation scratch too small for row width %ld\r\n",
               (long)src_w);
        lv_display_flush_ready(display);
        return;
    }

    if (max_chunk_rows > (uint32_t)src_h) {
        max_chunk_rows = (uint32_t)src_h;
    }

    if (max_chunk_rows > 1u) {
        max_chunk_rows &= ~1u;
        if (max_chunk_rows == 0u) {
            max_chunk_rows = 1u;
        }
    }

    uint32_t row_offset = 0u;
    bool te_synced_for_flush = false;

    while (row_offset < (uint32_t)src_h) {
        uint32_t rows_left =
            (uint32_t)src_h - row_offset;

        uint32_t chunk_rows =
            (rows_left < max_chunk_rows)
                ? rows_left
                : max_chunk_rows;

        /*
         * Because the original invalidated area height is 2-pixel aligned,
         * all normal chunks remain even. Preserve an even split when possible.
         */
        if (chunk_rows > 1u &&
            chunk_rows < rows_left &&
            (chunk_rows & 1u)) {
            chunk_rows--;
        }

        lv_area_t chunk_area = {
            .x1 = area->x1,
            .x2 = area->x2,
            .y1 = area->y1 + (int32_t)row_offset,
            .y2 = area->y1 + (int32_t)row_offset + (int32_t)chunk_rows - 1
        };

        lv_area_t physical_area = chunk_area;
        lv_display_rotate_area(display, &physical_area);

        const int32_t dst_w =
            physical_area.x2 - physical_area.x1 + 1;

        const uint8_t *chunk_src =
            px_map + ((size_t)row_offset * (size_t)src_w * 2u);

        rotate_rgb565_fast(
            chunk_src,
            s_rotate_buf,
            src_w,
            (int32_t)chunk_rows,
            rotation);

        const uint32_t physical_w =
            (uint32_t)(physical_area.x2 - physical_area.x1 + 1);

        const uint32_t physical_h =
            (uint32_t)(physical_area.y2 - physical_area.y1 + 1);

        const uint32_t byte_count =
            physical_w * physical_h * 2u;

        const bool final_chunk =
            (row_offset + chunk_rows) >= (uint32_t)src_h;

        AMOLED_2IN41_SetWindows(
            (uint32_t)physical_area.x1,
            (uint32_t)physical_area.y1,
            (uint32_t)physical_area.x2 + 1u,
            (uint32_t)physical_area.y2 + 1u);

        if (!te_synced_for_flush) {
            lvgl_wait_for_te();
            te_synced_for_flush = true;
        }

        QSPI_Select(qspi);
        QSPI_Pixel_Write(qspi, 0x2c);

        lvgl_start_dma(
            s_rotate_buf,
            byte_count,
            final_chunk);

        if (!final_chunk) {
            /*
             * Scratch is single-buffered, so wait until this chunk is fully
             * transmitted before reusing it for the next rotated chunk.
             *
             * The DMA IRQ still acknowledges completion, but it does not call
             * lv_display_flush_ready() for intermediate chunks.
             */
            while (dma_channel_is_busy(dma_tx)) {
                tight_loop_contents();
            }

            /*
             * The IRQ normally deselects QSPI. If interrupt servicing happens
             * just after the busy flag clears, wait until it has acknowledged
             * the channel before configuring the next transfer.
             */
            while (dma_channel_get_irq0_status(dma_tx)) {
                tight_loop_contents();
            }
        }

        row_offset += chunk_rows;
    }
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

        /*
         * Touch controller reports coordinates in the physical panel
         * coordinate system (450x600). LVGL applies display rotation to the
         * pointer device automatically.
         */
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

    /*
     * Keep the large LVGL draw buffer in PSRAM, but place the rotation scratch
     * in RP2350 internal SRAM for much faster CPU writes during 90/180/270 deg
     * software rotation.
     */
    static uint8_t s_rotate_sram[ROTATE_BUF_BYTES] __attribute__((aligned(4)));
    s_rotate_buf = s_rotate_sram;

    if (s_draw_buf == NULL) {
        printf(
            "ERROR: unable to allocate LVGL PSRAM draw buffer "
            "(draw=%u bytes)\r\n",
            (unsigned)DRAW_BUF_BYTES);
        return NULL;
    }

    printf(
        "LVGL draw buffer:   %u bytes PSRAM @ %p\r\n",
        (unsigned)DRAW_BUF_BYTES,
        (void *)s_draw_buf);

    printf(
        "LVGL rotate buffer: %u bytes SRAM  @ %p\r\n",
        (unsigned)ROTATE_BUF_BYTES,
        (void *)s_rotate_buf);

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

    /*
     * Enable RM690B0 TE output and configure the RP2350 input.
     * This is shared by 0/90/180/270 degree flush paths.
     */
    lvgl_te_init();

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
