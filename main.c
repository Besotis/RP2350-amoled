#include <stdio.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"

#include "DEV_Config.h"
#include "qspi_pio.h"
#include "AMOLED_2in41.h"
#include "FT6336U.h"

static void core1_entry(void);

int main(void)
{
    /* Board GPIO / I2C / ADC setup */
    if (DEV_Module_Init() != 0) {
        return -1;
    }

    printf("RP2350 AMOLED startup\r\n");

    /* Keep Waveshare power-button handling on core 1. */
    multicore_launch_core1(core1_entry);

    /* AMOLED QSPI interface */
    QSPI_GPIO_Init(qspi);
    QSPI_PIO_Init(qspi);
    QSPI_4Wrie_Mode(&qspi);

    /* AMOLED controller */
    AMOLED_2IN41_Init();
    AMOLED_2IN41_SetBrightness(100);
    AMOLED_2IN41_Clear(BLACK);

    /* Capacitive touch controller */
    FT6336U_Init(FT6336U_Point_Mode);

    printf("Display initialized: %u x %u\r\n",
           AMOLED_2IN41_WIDTH,
           AMOLED_2IN41_HEIGHT);
    printf("Touch initialized\r\n");
    printf("Ready for LVGL\r\n");

    /*
     * LVGL will be initialized here next.
     * For now, keep the hardware running with a clean black screen.
     */
    while (true) {
        tight_loop_contents();
    }
}

static void core1_entry(void)
{
    uint32_t press_time = 0;

    while (true) {
        DEV_Delay_ms(5);

        if (DEV_Digital_Read(BAT_KEY) == 0) {
            press_time++;

            /* About 1.5 s long press -> power off. */
            if (press_time > 300) {
                press_time = 0;
                DEV_Digital_Write(BAT_Control, 0);
            }
        } else {
            press_time = 0;
        }
    }
}
