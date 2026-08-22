#include <stdio.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"

#include "lvgl.h"

#include "DEV_Config.h"
#include "qspi_pio.h"
#include "AMOLED_2in41.h"
#include "FT6336U.h"

#include "lvgl_port.h"
#include "ui/ui.h"

#include "app/imu.h"
#include "app/orientation.h"
#include "app/navigation.h"

static void core1_entry(void);

int main(void)
{
    if (DEV_Module_Init() != 0) {
        return -1;
    }

    printf("RP2350 AMOLED startup\r\n");

    multicore_launch_core1(core1_entry);

    /* AMOLED QSPI interface */
    QSPI_GPIO_Init(qspi);
    QSPI_PIO_Init(qspi);
    QSPI_4Wrie_Mode(&qspi);

    /* AMOLED controller */
    AMOLED_2IN41_Init();
    AMOLED_2IN41_SetBrightness(100);
    AMOLED_2IN41_Clear(BLACK);

    /* Capacitive touch */
    FT6336U_Init(FT6336U_Point_Mode);

    /* IMU */
    app_imu_init();

    /* LVGL 9.5 */
    lv_init();

    lv_display_t *display = lvgl_port_init();
    if (display == NULL) {
        printf("LVGL port initialization failed\r\n");

        while (true) {
            sleep_ms(1000);
        }
    }

    /* SquareLine Studio generated UI */
    ui_init();

    /* App-side navigation, kept outside generated SquareLine files */
    app_navigation_init();

    /* Automatic portrait/landscape rotation */
    app_orientation_init(display);

    printf("SquareLine UI initialized\r\n");

    while (true) {
        lv_timer_handler();
        app_orientation_update();
        sleep_ms(5);
    }
}

static void core1_entry(void)
{
    uint32_t press_time = 0;

    while (true) {
        DEV_Delay_ms(5);

        if (DEV_Digital_Read(BAT_KEY) == 0) {
            press_time++;

            if (press_time > 300) {
                press_time = 0;
                DEV_Digital_Write(BAT_Control, 0);
            }
        }
        else {
            press_time = 0;
        }
    }
}