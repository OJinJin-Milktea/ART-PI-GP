#ifndef __BSP_KEY_H__
#define __BSP_KEY_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>

#ifdef __cplusplus
extern "C" {
#endif

/************************* 硬件配置 *************************/
// 按键数量
#define BSP_KEY_NUM 4

// 按键引脚定义（使用 RT-Thread GPIO 框架 GET_PIN 宏）
// 请根据你的实际硬件连接修改这里
#define BSP_KEY_OK_PIN    GET_PIN(B, 0)  // 确认键
#define BSP_KEY_ESC_PIN   GET_PIN(B, 1)  // 返回键
#define BSP_KEY_UP_PIN    GET_PIN(B, 2)  // 上键
#define BSP_KEY_DOWN_PIN  GET_PIN(H, 2)  // 下键

// 按键触发电平（你的硬件：按下=低电平）
#define BSP_KEY_PRESS_LEVEL PIN_LOW

/************************* 时间参数配置（单位：ms） *************************/
// 消抖时间（有 100nF 硬件消抖可设为 10-20ms）
#define BSP_KEY_DEBOUNCE_TIME 15
// 长按触发时间（按住超过此时间触发长按事件）
#define BSP_KEY_LONG_PRESS_TIME 1000
// 连续按触发间隔（长按后每隔此时间触发一次连续事件）
#define BSP_KEY_CONTINUOUS_INTERVAL 200
// 双击最大间隔时间（两次单击间隔小于此时间视为双击）
#define BSP_KEY_DOUBLE_CLICK_TIME 300

/************************* 按键编码定义 *************************/
#define BSP_KEY_OK    0x01
#define BSP_KEY_ESC   0x02
#define BSP_KEY_UP    0x03
#define BSP_KEY_DOWN  0x04

/************************* 事件类型定义 *************************/
#define BSP_KEY_EVENT_RELEASED   0x00  // 按键释放
#define BSP_KEY_EVENT_PRESSED    0x01  // 按键按下（单击）
#define BSP_KEY_EVENT_LONG_PRESS 0x02  // 长按触发
#define BSP_KEY_EVENT_CONTINUOUS 0x03  // 连续按
#define BSP_KEY_EVENT_DOUBLE_CLICK 0x04 // 双击

/************************* 驱动配置 *************************/
#define BSP_KEY_DEVICE_NAME "key0"
#define BSP_KEY_EVENT_QUEUE_SIZE 16  // 事件队列大小

/************************* 线程配置 *************************/
#define BSP_KEY_THREAD_NAME      "key_scan"
#define BSP_KEY_THREAD_STACK_SIZE 512
#define BSP_KEY_THREAD_PRIORITY  (RT_THREAD_PRIORITY_MAX / 2)
#define BSP_KEY_THREAD_TIMESLICE 20

/************************* 按键事件结构体 *************************/
struct bsp_key_event
{
    rt_uint8_t  key;       // 按键编码
    rt_uint8_t  event;     // 事件类型
    rt_uint32_t timestamp; // 时间戳（单位：ms）
};

#ifdef __cplusplus
}
#endif

#endif /* __BSP_KEY_H__ */