#include <rtthread.h>
#include "bsp_oled.h"
#include "bsp_oled_fonts.h"

static void oled_test_thread(void *parameter)
{
    // 初始化OLED
    if (bsp_oled_init() != RT_EOK) {
        rt_kprintf("OLED init failed!\n");
        return;
    }

    // 显示测试
    bsp_oled_set_cursor(0, 0);
    bsp_oled_write_string("ART-Pi H750", Font_7x10, OLED_WHITE);

    bsp_oled_set_cursor(0, 16);
    bsp_oled_write_string("RT-Thread 5.x", Font_7x10, OLED_WHITE);

    bsp_oled_set_cursor(0, 32);
    bsp_oled_write_string("SSD1306 OLED", Font_7x10, OLED_WHITE);

    bsp_oled_set_cursor(0, 48);
    bsp_oled_write_string("Software I2C", Font_7x10, OLED_WHITE);

    // 刷新屏幕
    bsp_oled_update_screen();

    while (1) {
        rt_thread_mdelay(1000);
    }
}

int oled_test(void)
{
    rt_thread_t tid = rt_thread_create("oled_test", oled_test_thread, RT_NULL, 1024, 25, 10);
    if (tid != RT_NULL) {
        rt_thread_startup(tid);
    }
    return RT_EOK;
}
//INIT_APP_EXPORT(oled_test);