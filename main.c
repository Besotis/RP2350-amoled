#include "DEV_Config.h"
#include "AMOLED_2in41.h"
#include "qspi_pio.h"
#include "QMI8658.h"
#include "PCF85063A.h"
#include "FT6336U.h"
#include "image.h"
#include "GUI_Paint.h"
#include "psram_tool.h"
#include "rp_pico_alloc.h"
#include "pico/multicore.h"  

int flag=0;
uint8_t i2c_lock = 0;
#define I2C_LOCK() i2c_lock = 1
#define I2C_UNLOCK() i2c_lock = 0

void Touch_INT_callback(uint gpio, uint32_t events);
void core1_entry();

int main() 
{
    if(DEV_Module_Init()!=0){
        return -1;
    }
    
    /*PWR*/
    multicore_launch_core1(core1_entry);

    /*QSPI PIO Init*/
    QSPI_GPIO_Init(qspi);
    QSPI_PIO_Init(qspi);
    QSPI_4Wrie_Mode(&qspi);
    
    /*AMOLED Init*/
    printf("2.41inch AMOLED demo...\r\n");
    AMOLED_2IN41_Init();
    AMOLED_2IN41_SetBrightness(100);
    
    UDOUBLE Imagesize = AMOLED_2IN41_HEIGHT*AMOLED_2IN41_WIDTH*2;
    UWORD *BlackImage;
    if((BlackImage = (UWORD *)rp_mem_malloc(Imagesize)) == NULL) {
        printf("Failed to apply for black memory...\r\n");
        exit(0);
    }

    /*1.Create a new image cache named IMAGE_RGB and fill it with white*/    
    Paint_NewImage((UBYTE *)BlackImage, AMOLED_2IN41.WIDTH, AMOLED_2IN41.HEIGHT, 0, WHITE);
    Paint_SetScale(65);
    Paint_SetRotate(ROTATE_0);
    Paint_Clear(RED);
    AMOLED_2IN41_Display(BlackImage);
    DEV_Delay_ms(3000);

    /* GUI */
    printf("drawing...\r\n");
    /*2.Drawing on the image*/
#if 1
    Paint_DrawPoint(17, 21, BLACK, DOT_PIXEL_2X2, DOT_FILL_RIGHTUP);
    Paint_DrawPoint(17, 26, BLACK, DOT_PIXEL_3X3, DOT_FILL_RIGHTUP); 
    Paint_DrawPoint(17, 31, BLACK, DOT_PIXEL_4X4, DOT_FILL_RIGHTUP); 
    Paint_DrawPoint(17, 36, BLACK, DOT_PIXEL_5X5, DOT_FILL_RIGHTUP); 
    Paint_DrawPoint(17, 42, BLACK, DOT_PIXEL_6X6, DOT_FILL_RIGHTUP);

    Paint_DrawLine(25, 20, 55, 50, MAGENTA, DOT_PIXEL_2X2, LINE_STYLE_SOLID);
    Paint_DrawLine(25, 50, 55, 20, MAGENTA, DOT_PIXEL_2X2, LINE_STYLE_SOLID);  

    Paint_DrawLine(95, 35, 125, 35, CYAN, DOT_PIXEL_1X1, LINE_STYLE_DOTTED); 
    Paint_DrawLine(110, 20, 110, 50, CYAN, DOT_PIXEL_1X1, LINE_STYLE_DOTTED);  

    Paint_DrawRectangle(25, 20, 55, 50, RED, DOT_PIXEL_2X2, DRAW_FILL_EMPTY);   
    Paint_DrawRectangle(60, 20, 90, 50, BLUE, DOT_PIXEL_2X2, DRAW_FILL_FULL); 

    Paint_DrawCircle(110, 35, 15, GREEN, DOT_PIXEL_1X1, DRAW_FILL_EMPTY);
    Paint_DrawCircle(145, 35, 15, GREEN, DOT_PIXEL_1X1, DRAW_FILL_FULL);  

    Paint_DrawNum (70, 55, 9.87654321, &Font24, 5, WHITE, BLACK);
    Paint_DrawString_EN(16, 55, "My First", &Font24, 0x000f, 0xfff0);
    Paint_DrawString_CN(16, 75, "��ӭʹ��", &Font24CN, WHITE, BLUE);
    Paint_DrawString_EN(16, 115, "MGtools", &Font24, RED, WHITE); 

    AMOLED_2IN41_Display(BlackImage);
    DEV_Delay_ms(1000);
#endif

#if 1
    /*3.Refresh the picture in RAM to LCD*/
    Paint_DrawImage(gImage_2inch41_1,0,0,AMOLED_2IN41.WIDTH,AMOLED_2IN41.HEIGHT);
    AMOLED_2IN41_Display(BlackImage);
    DEV_Delay_ms(100);
#endif

#if 1
    /*4.Display six-axis sensor and rtc data*/
    float acc[3], gyro[3];
    char str[3];
    unsigned int tim_count,result = 0;
    const float conversion_factor = 3.299f / (1 << 12) * 3;
    QMI8658_init();
    PCF85063A_Init();
    datetime_t Now_time;
    // Now_time.year = 2025;
    // Now_time.month = 4;
    // Now_time.day = 9;
    // Now_time.dotw = 3;
    // Now_time.hour = 8;
    // Now_time.min = 8;
    // Now_time.sec = 8;
    // PCF85063A_Set_All(Now_time);
    FT6336U_Init(FT6336U_Gesture_Mode);
    DEV_KEY_Config(Touch_INT_PIN);
    DEV_IRQ_SET(Touch_INT_PIN, GPIO_IRQ_EDGE_RISE, &Touch_INT_callback);
    
    Paint_Clear(WHITE);
    Paint_DrawRectangle(0, 0, 450, 150, 0XF410, DOT_PIXEL_2X2, DRAW_FILL_FULL);
    Paint_DrawRectangle(0, 150, 450, 300, 0X4F30, DOT_PIXEL_2X2, DRAW_FILL_FULL);
    Paint_DrawRectangle(0, 300, 450, 450, 0X2595, DOT_PIXEL_2X2, DRAW_FILL_FULL);
    Paint_DrawRectangle(0, 450, 450, 600, 0XAD55, DOT_PIXEL_2X2, DRAW_FILL_FULL);
    
    Paint_DrawString_EN(45, 63, "Double Click Quit", &Font24, BLACK, 0XF410);
    Paint_DrawString_EN(45, 169, "ACC_X = " , &Font24, BLACK, 0X4F30); 
    Paint_DrawString_EN(45, 213, "ACC_Y = " , &Font24, BLACK, 0X4F30);
    Paint_DrawString_EN(45, 256, "ACC_Z = ", &Font24, BLACK, 0X4F30);
    Paint_DrawString_EN(45, 319, "GYR_X = ", &Font24, BLACK, 0X2595);
    Paint_DrawString_EN(45, 362, "GYR_Y = ", &Font24, BLACK, 0X2595);
    Paint_DrawString_EN(45, 405, "GYR_Z = ", &Font24, BLACK, 0X2595);
    Paint_DrawString_EN(45, 469, "RTC_H = ", &Font24, BLACK, 0XAD55);
    Paint_DrawString_EN(45, 512, "RTC_M = ", &Font24, BLACK, 0XAD55);
    Paint_DrawString_EN(45, 555, "RTC_S = ", &Font24, BLACK, 0XAD55);
    AMOLED_2IN41_Display(BlackImage);

    while (true)
    {
        while(i2c_lock);
        I2C_LOCK();
        QMI8658_read_xyz(acc, gyro, &tim_count);
        PCF85063A_Read_now(&Now_time);
        I2C_UNLOCK();
        result = adc_read();
        printf("Raw value: 0x%03x, voltage: %f V\n", result, result * conversion_factor);
        // printf("acc_x   = %4.3fmg , acc_y  = %4.3fmg , acc_z  = %4.3fmg\r\n", acc[0], acc[1], acc[2]);
        // printf("gyro_x  = %4.3fdps, gyro_y = %4.3fdps, gyro_z = %4.3fdps\r\n", gyro[0], gyro[1], gyro[2]);
        // printf("tim_count = %d\r\n", tim_count);
        
        Paint_DrawRectangle(180, 160, 400, 290, 0X4F30, DOT_PIXEL_2X2, DRAW_FILL_FULL);
        Paint_DrawRectangle(180, 310, 400, 440, 0X2595, DOT_PIXEL_2X2, DRAW_FILL_FULL);
        Paint_DrawRectangle(180, 460, 400, 590, 0XAD55, DOT_PIXEL_2X2, DRAW_FILL_FULL);
        Paint_DrawNum(180, 169, acc[0], &Font24, 2, BLACK , 0X4F30);
        Paint_DrawNum(180, 213, acc[1], &Font24, 2, BLACK , 0X4F30);
        Paint_DrawNum(180, 256, acc[2], &Font24, 2, BLACK, 0X4F30);
        Paint_DrawNum(180, 319, gyro[0], &Font24, 2, BLACK, 0X2595);
        Paint_DrawNum(180, 362, gyro[1], &Font24, 2, BLACK, 0X2595);
        Paint_DrawNum(180, 405, gyro[2], &Font24, 2, BLACK, 0X2595);
        sprintf(str, "%02d", Now_time.hour);
        Paint_DrawString_EN(180, 469, str, &Font24, BLACK, 0XAD55);
        sprintf(str, "%02d", Now_time.min);
        Paint_DrawString_EN(180, 512, str,  &Font24, BLACK, 0XAD55);
        sprintf(str, "%02d", Now_time.sec);
        Paint_DrawString_EN(180, 555, str,  &Font24, BLACK, 0XAD55);

        AMOLED_2IN41_DisplayWindows(180, 160, 400, 590, BlackImage);
        DEV_Delay_ms(100);
        if (flag == 1)
        {
            flag = 0;
            break;
        }
    }
#endif

#if 1
    /*5.Drawing test*/
    while(i2c_lock);
    I2C_LOCK();
    FT6336U_Init(FT6336U_Point_Mode);
    I2C_UNLOCK();
    Paint_Clear(WHITE);
    AMOLED_2IN41_Display(BlackImage);
    Paint_DrawRectangle(0, 0, 450, 60, 0X2595, DOT_PIXEL_2X2, DRAW_FILL_FULL);
    Paint_DrawString_EN(140, 30, "Touch test", &Font24, BLACK, 0X2595);
    AMOLED_2IN41_Display(BlackImage);
    while (true)
    {
        if (flag)
        {
            while(i2c_lock);
            I2C_LOCK();
            FT6336U_Get_Point();
            I2C_UNLOCK();
            Paint_DrawPoint(FT6336U.touch1_x, FT6336U.touch1_y, RED, DOT_PIXEL_8X8, DOT_FILL_AROUND);
            FT6336U.touch1_x = (FT6336U.touch1_x >> 1) << 1;
            FT6336U.touch1_y = (FT6336U.touch1_y >> 1) << 1;
            AMOLED_2IN41_DisplayWindows(FT6336U.touch1_x, FT6336U.touch1_y, FT6336U.touch1_x + 8, FT6336U.touch1_y + 8, BlackImage);
            if(FT6336U.touch_num > 1)
            {
                Paint_DrawPoint(FT6336U.touch2_x, FT6336U.touch2_y, RED, DOT_PIXEL_8X8, DOT_FILL_AROUND);
                FT6336U.touch2_x = (FT6336U.touch2_x >> 1) << 1;
                FT6336U.touch2_y = (FT6336U.touch2_y >> 1) << 1;
                AMOLED_2IN41_DisplayWindows(FT6336U.touch2_x, FT6336U.touch2_y, FT6336U.touch2_x + 8, FT6336U.touch2_y + 8, BlackImage);
            }
            // printf("X:%d Y:%d\r\n", FT6336U.touch1_x, FT6336U.touch1_y);
            flag = 0;
        }
        __asm__ volatile("nop");
    }
#endif

     /* Module Exit */
     free(BlackImage);
     BlackImage = NULL;
     
     DEV_Module_Exit();
}

void Touch_INT_callback(uint gpio, uint32_t events)
{
    if(i2c_lock)return;
    if (gpio == Touch_INT_PIN)
    {
        if(FT6336U.mode != FT6336U_Point_Mode)
        {
            uint8_t gesture = FT6336U_Get_Gesture();
                
            if (gesture == FT6336U_Gesture_Double_Click)
            {
                flag = 1;
            }
        }
        else
        {
            static int y_point_old,x_point_old;
            FT6336U_Get_Point();
            if(FT6336U.touch1_x != x_point_old || FT6336U.touch1_y != y_point_old)
            {
                flag = 1;
            }
            y_point_old = FT6336U.touch1_x;
            x_point_old = FT6336U.touch1_y;
        }
    }
}

void core1_entry() {
    static int press_time = 0;
    while(1)
    {
        DEV_Delay_ms(5); 
        if(DEV_Digital_Read(BAT_KEY) == 0)
        {
            press_time++;
            if(press_time > 300)//shutdown  
            {
            press_time = 0;
            DEV_Digital_Write(BAT_Control, 0);
            }
        }
        else
        {
            press_time = 0;
        }
    }
}

