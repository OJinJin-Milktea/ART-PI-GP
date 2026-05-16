#ifndef __BSP_TSW30_H__
#define __BSP_TSW30_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <drivers/sensor_v2.h>
#include <board.h>
#include <drivers/adc.h>

/* ==================== 硬件配置 (硬编码，固定接线) ==================== */
#define TSW30_ADC_DEV_NAME    "adc1"    /* 固定使用 ADC1 */
#define TSW30_ADC_CHANNEL     1         /* 固定使用通道 0 (INP0) */

/* 用户自定义控制命令 (用于标定)
 * 注意：必须 > RT_SENSOR_CTRL_USER_CMD_START (0x100)
 */
#define TSW30_CTRL_SET_CALIB_CLEAR (0x101)  /* 标定清水 */
#define TSW30_CTRL_SET_CALIB_TURBID (0x102) /* 标定浑浊水 */

/**
 * @brief 初始化 TSW30 (无需传参，参数从 Kconfig 读取)
 */
int tsw30_init(void);

#endif