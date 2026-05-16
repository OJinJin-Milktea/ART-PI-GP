#include <rtthread.h>
#include <rtdevice.h>
#include "bsp_beep.h"

static void beep_test_thread(void *parameter)
{
    rt_device_t beep_dev;
    
    // 查找蜂鸣器设备
    beep_dev = rt_device_find(BSP_BEEP_DEVICE_NAME);
    if (beep_dev == RT_NULL)
    {
        rt_kprintf("beep_test: device not found!\n");
        return;
    }
    
    // 打开设备
    if (rt_device_open(beep_dev, RT_DEVICE_FLAG_RDWR) != RT_EOK)
    {
        rt_kprintf("beep_test: open failed!\n");
        return;
    }
    
    rt_kprintf("beep_test: start testing...\n");
    
    while (1)
    {
        // 1. 打开蜂鸣器 1 秒
        rt_kprintf("beep_test: ON 1000ms\n");
        rt_device_control(beep_dev, BUZZER_CTL_ON, RT_NULL);
        rt_thread_mdelay(1000);
        
        // 2. 关闭蜂鸣器 0.5 秒
        rt_kprintf("beep_test: OFF\n");
        rt_device_control(beep_dev, BUZZER_CTL_OFF, RT_NULL);
        rt_thread_mdelay(500);
        
        // 3. 使用 BEEP 命令响 500ms
        rt_uint32_t ms = 500;
        rt_kprintf("beep_test: BEEP 500ms\n");
        rt_device_control(beep_dev, BUZZER_CTL_BEEP, &ms);
        rt_thread_mdelay(1000); // 等待自动关闭
        
        // 4. 翻转测试
        rt_kprintf("beep_test: TOGGLE -> ON\n");
        rt_device_control(beep_dev, BUZZER_CTL_TOGGLE, RT_NULL);
        rt_thread_mdelay(500);
        rt_kprintf("beep_test: TOGGLE -> OFF\n");
        rt_device_control(beep_dev, BUZZER_CTL_TOGGLE, RT_NULL);
        rt_thread_mdelay(1000);
    }
}

int beep_test_init(void)
{
    rt_thread_t tid;
    
    tid = rt_thread_create("beep_test",
                           beep_test_thread,
                           RT_NULL,
                           1024,
                           RT_THREAD_PRIORITY_MAX / 2 + 1,
                           20);
    if (tid != RT_NULL)
        rt_thread_startup(tid);
    
    return RT_EOK;
}

//INIT_APP_EXPORT(beep_test_init);