#ifndef __BSP_PH_TEMP_H__
#define __BSP_PH_TEMP_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <drivers/sensor_v2.h>
#include <board.h>
#include <drivers/adc.h>

/* ==================== 硬件配置 (请根据实际接线修改) ==================== */
#define PH_TEMP_ADC_DEV_NAME    "adc3"    /* ADC设备名称 */
#define PH_TEMP_ADC_CHANNEL     1        /* To引脚对应的ADC通道 */

/* 用户自定义控制命令
 * 注意：必须 > RT_SENSOR_CTRL_USER_CMD_START (0x100)
 */
#define PH_TEMP_CTRL_SET_B_VALUE    (0x101)  /* 设置NTC热敏电阻B值 */
#define PH_TEMP_CTRL_CALIB_SINGLE   (0x102)  /* 单点温度校准 */

/**
 * @brief 初始化PH模块板载温度传感器
 */
int ph_temp_init(void);

#endif