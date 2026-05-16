#include <rtthread.h>
#include <rtdevice.h>
#include "bsp_key.h"

static void key_app_thread(void *parameter)
{
    rt_device_t key_dev;
    struct bsp_key_event event;
    
    // 查找按键设备
    key_dev = rt_device_find(BSP_KEY_DEVICE_NAME);
    if (key_dev == RT_NULL)
    {
        rt_kprintf("key_app: key device not found!\n");
        return;
    }
    
    // 打开按键设备（此时扫描线程会自动启动）
    if (rt_device_open(key_dev, RT_DEVICE_FLAG_RDONLY) != RT_EOK)
    {
        rt_kprintf("key_app: failed to open key device!\n");
        return;
    }
    
    rt_kprintf("key_app: key device opened successfully\n");
    
    while (1)
    {
        // 读取按键事件（阻塞式读取，没有事件时会休眠）
        if (rt_device_read(key_dev, 0, &event, sizeof(event)) == sizeof(event))
        {
            switch (event.key)
            {
                case BSP_KEY_OK:
                    switch (event.event)
                    {
                        case BSP_KEY_EVENT_PRESSED:
                            rt_kprintf("OK键按下 (时间: %dms)\n", event.timestamp);
                            break;
                        case BSP_KEY_EVENT_RELEASED:
                            rt_kprintf("OK键释放 (时间: %dms)\n", event.timestamp);
                            break;
                        case BSP_KEY_EVENT_LONG_PRESS:
                            rt_kprintf("OK键长按 (时间: %dms)\n", event.timestamp);
                            break;
                        case BSP_KEY_EVENT_CONTINUOUS:
                            rt_kprintf("OK键连续按 (时间: %dms)\n", event.timestamp);
                            break;
                        case BSP_KEY_EVENT_DOUBLE_CLICK:
                            rt_kprintf("OK键双击 (时间: %dms)\n", event.timestamp);
                            break;
                    }
                    break;
                    
                case BSP_KEY_ESC:
                    if (event.event == BSP_KEY_EVENT_PRESSED)
                        rt_kprintf("ESC键按下\n");
                    break;
                    
                case BSP_KEY_UP:
                    if (event.event == BSP_KEY_EVENT_PRESSED)
                        rt_kprintf("上键按下\n");
                    break;
                    
                case BSP_KEY_DOWN:
                    if (event.event == BSP_KEY_EVENT_PRESSED)
                        rt_kprintf("下键按下\n");
                    break;
            }
        }
    }
}

int key_app_init(void)
{
    rt_thread_t tid;
    
    tid = rt_thread_create("key_app",
                           key_app_thread,
                           RT_NULL,
                           1024,
                           RT_THREAD_PRIORITY_MAX / 2 + 1,
                           20);
    
    if (tid != RT_NULL)
        rt_thread_startup(tid);
    
    return RT_EOK;
}
//INIT_APP_EXPORT(key_app_init);