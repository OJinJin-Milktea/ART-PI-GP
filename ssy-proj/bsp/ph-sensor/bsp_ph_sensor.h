#ifndef __BSP_PH_SENSOR_H__
#define __BSP_PH_SENSOR_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <drivers/sensor_v2.h>
#include <board.h>
#include <drivers/adc.h>

/* ==================== 硬件配置 (硬编码，固定接线) ==================== */
#define PH_SENSOR_ADC_DEV_NAME    "adc3"    /* 固定使用 ADC1 */
#define PH_SENSOR_ADC_CHANNEL     0         /* 固定使用通道  (INP1) */

/* 用户自定义控制命令 (用于标定)
 * 注意：必须 > RT_SENSOR_CTRL_USER_CMD_START (0x100)
 */
#define PH_SENSOR_CTRL_CALIB_PH4  (0x101)  /* 标定PH4.00缓冲液 */
#define PH_SENSOR_CTRL_CALIB_PH7  (0x102)  /* 标定PH7.00缓冲液 */
#define PH_SENSOR_CTRL_SET_TEMP   (0x103)  /* 设置环境温度(℃)用于补偿 */
#define PH_CTRL_TEMP_COMP_ENABLE  (0x104)  /* 使能温度补偿 */
#define PH_CTRL_TEMP_COMP_DISABLE (0x105)  /* 禁用温度补偿 */
#define PH_SENSOR_CTRL_GET_VOLTAGE  (0x106)  /* 获取当前ADC电压值(V) */
/**
 * @brief 初始化PH传感器 (无需传参，参数从宏定义读取)
 */
int ph_sensor_init(void);

#endif