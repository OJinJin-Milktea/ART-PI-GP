#include "ledtest.h"

/* 线程通用配置 */
#define LED_THREAD_STACK_SIZE (1024)
#define LED_THREAD_PRIORITY (RT_THREAD_PRIORITY_MAX - 2)
#define LED_THREAD_TIMESLICE (10)
#define LED_THREAD_NAME "led_task"
/* ART-Pi 板载LED0硬件引脚：PI8，与硬件设计完全匹配 */
#define LED_PIN GET_PIN(I, 8)

/* 线程句柄静态定义，仅本文件可见，符合封装性要求，避免全局污染 */
static rt_thread_t led_tid = RT_NULL;

/**
 * @brief  LED线程入口函数，仅负责LED闪烁的业务逻辑
 * @param  parameter: 线程入口参数，无业务参数时传RT_NULL
 * @retval 无
 */
static void led_thread_entry(void *parameter)
{
    /* 线程主循环，常驻执行，符合RT-Thread线程设计规范 */
    while (1)
    {
        /* 点亮LED */
        rt_pin_write(LED_PIN, PIN_HIGH);
        /* 线程级延时500ms，主动让出CPU，不阻塞系统调度 */
        rt_thread_mdelay(500);

        /* 熄灭LED */
        rt_pin_write(LED_PIN, PIN_LOW);
        /* 线程级延时500ms */
        rt_thread_mdelay(500);
    }
}

/**
 * @brief  LED线程初始化函数，负责硬件初始化和线程创建
 * @note   遵循RT-Thread自动初始化规范，通过INIT_APP_EXPORT自动执行
 * @retval RT_EOK: 初始化成功; -RT_ERROR: 线程创建失败
 */
int led_thread_init(void)
{
    /* 硬件初始化：配置LED引脚为推挽输出模式，在系统初始化阶段完成 */
    rt_pin_mode(LED_PIN, PIN_MODE_OUTPUT);

    /* 创建LED线程，参数完全符合RT-Thread主线仓线程创建规范 */
    rt_pin_mode(LED_PIN, PIN_MODE_OUTPUT);
    led_tid = rt_thread_create(
        LED_THREAD_NAME,
        led_thread_entry,
        RT_NULL,
        LED_THREAD_STACK_SIZE,
        LED_THREAD_PRIORITY,
        LED_THREAD_TIMESLICE);
    /* 线程创建结果校验，增强代码健壮性，符合RT-Thread错误处理规范 */
    if (led_tid != RT_NULL)
    {
        /* 启动线程，将线程加入就绪队列，等待系统调度 */
        rt_thread_startup(led_tid);
        rt_kprintf("[LED] Thread create success!\n");
        return RT_EOK;
    }
    else
    {
        rt_kprintf("[LED] Thread create failed!\n");
        return -RT_ERROR;
    }
}

/* 导出到应用层自动初始化，执行顺序：组件初始化 → 本函数 → main线程 */

INIT_APP_EXPORT(led_thread_init);