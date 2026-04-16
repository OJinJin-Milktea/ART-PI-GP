#ifndef __BSP_DS18B20_H__
#define __BSP_DS18B20_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <drivers/sensor_v2.h>
#include <board.h>

/* 高精度微秒延时（基于SysTick，STM32通用，最大延时1ms，满足DS18B20所有时序） */
static void ds18b20_udelay(uint32_t us)
{
    /* 断言：防止延时超过1ms（SysTick重载周期） */
    RT_ASSERT(us <= 1000);

    uint32_t ticks = us * (SystemCoreClock / 1000000);
    uint32_t start = SysTick->VAL;
    uint32_t load = SysTick->LOAD;

    /* 关中断，防止时序被打断 */
    rt_base_t level = rt_hw_interrupt_disable();

    while (1)
    {
        uint32_t current = SysTick->VAL;
        uint32_t elapsed;

        /* 处理计数器溢出（向下计数） */
        if (current <= start)
        {
            elapsed = start - current;
        }
        else
        {
            elapsed = (start + load + 1) - current;
        }

        if (elapsed >= ticks)
        {
            break;
        }
    }

    /* 恢复中断 */
    rt_hw_interrupt_enable(level);
}

/* 正确的宏定义，用于全局替换 */
#define DELAY(us) ds18b20_udelay(us)

#define DATA_PIN                 BSP_DS18B20_DATA_PIN


/* 线程初始化函数声明 */
int ds18b20_init(void);

#endif /* __BSP_DS18B20_H__ */