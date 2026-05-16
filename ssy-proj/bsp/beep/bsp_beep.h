#ifndef __BSP_BEEP_H__
#define __BSP_BEEP_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>

#ifdef __cplusplus
extern "C" {
#endif

/************************* 硬件配置 *************************/
#define BSP_BEEP_PIN          GET_PIN(A, 6)   // PA6 控制蜂鸣器

/************************* 设备名称 *************************/
#define BSP_BEEP_DEVICE_NAME  "buzzer"

/************************* 控制命令 *************************/
#define BUZZER_CTL_ON         1    // 打开蜂鸣器
#define BUZZER_CTL_OFF        2    // 关闭蜂鸣器
#define BUZZER_CTL_TOGGLE     3    // 翻转蜂鸣器状态
#define BUZZER_CTL_BEEP       4    // 蜂鸣器响指定时长(ms)，参数：rt_uint32_t *p_ms

#ifdef __cplusplus
}
#endif

#endif /* __BSP_BEEP_H__ */