#ifndef __BSP_DS18B20_H__
#define __BSP_DS18B20_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <drivers/sensor_v2.h>
#include <board.h>

/* 引脚配置（使用 GET_PIN 宏） */
#define BSP_DS18B20_DATA_PIN      GET_PIN(H, 3)
#define DATA_PIN                  BSP_DS18B20_DATA_PIN

/* DWT 初始化（使能 CYCCNT） */
static inline void ds18b20_dwt_enable(void)
{
    if (!(DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk))
    {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
        DWT->CYCCNT = 0;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
}

/* 微秒延时（基于 DWT CYCCNT，无需额外定时器） */
static void ds18b20_udelay(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000U);
    while ((DWT->CYCCNT - start) < ticks);
}

#define DELAY(us)   ds18b20_udelay(us)

int ds18b20_init(void);

#endif /* __BSP_DS18B20_H__ */