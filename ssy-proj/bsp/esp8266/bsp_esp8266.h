#ifndef __BSP_ESP8266_H__
#define __BSP_ESP8266_H__

#include <rtthread.h>
#include <stm32h7xx.h>
#include "drv_common.h"
#include "drv_gpio.h"
#include <stdio.h> 
#include <rtdevice.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 配置参数 */
#define ESP8266_SERIAL_NAME        "uart1"
#define ESP8266_ECHO_BUF_SIZE      512
#define ESP8266_STATUS_BUF_SIZE    32
#define ESP8266_EXTRA_BUF_SIZE     1024
#define ESP8266_THREAD_STACK_SIZE  2048
#define ESP8266_THREAD_PRIORITY    12
#define ESP8266_LINE_BUF_SIZE      512  /* 单行最大长度 */

/* AT指令返回错误码 */
typedef enum {
    ESP8266_OK = 0,
    ESP8266_ERROR = -1,
    ESP8266_TIMEOUT = -2,
    ESP8266_PARAM_ERROR = -3,
    ESP8266_DEVICE_NOT_FOUND = -4,
} esp8266_err_t;

/* ESP8266模块信息结构体 */
typedef struct {
    char sdk_version[32];       /* SDK版本 */
    char firmware_version[32];  /* 固件版本 */
    char wifi_mac[18];          /* WiFi MAC地址 */
    char compile_time[64];      /* 编译时间 */
    rt_bool_t is_ready;         /* 模块是否准备就绪 */
    rt_bool_t wifi_connected;   /* WiFi是否已连接 */
    rt_bool_t wifi_got_ip;      /* 是否已获取IP */
} esp8266_info_t;

/* MQTT消息回调函数类型 */
typedef void (*mqtt_msg_cb_t)(const char *topic, const char *payload, rt_size_t payload_len);

/* ESP8266设备结构体 */
typedef struct {
    rt_device_t serial;                  /* 串口设备句柄 */
    struct rt_semaphore tx_sem;          /* 发送同步信号量 */
    struct rt_semaphore rx_sem;          /* 指令返回完成信号量 */
    
    char echo_buf[ESP8266_ECHO_BUF_SIZE];    /* 指令回显缓冲区 */
    char status_buf[ESP8266_STATUS_BUF_SIZE];/* 状态缓冲区(OK/ERROR) */
    char extra_buf[ESP8266_EXTRA_BUF_SIZE];  /* 附加内容缓冲区 */
    rt_size_t extra_len;                     /* 附加内容长度 */
    
    rt_bool_t is_waiting;                /* 是否正在等待指令返回 */
    rt_uint32_t current_timeout;         /* 当前指令超时时间 */
    
    mqtt_msg_cb_t mqtt_msg_cb;           /* MQTT消息接收回调 */
    
    esp8266_info_t info;                 /* 模块硬件信息 */
} esp8266_dev_t;

/* 全局设备实例 */
extern esp8266_dev_t esp8266_dev;

/* 基础API */
esp8266_err_t esp8266_init(void);
esp8266_err_t esp8266_send_at_cmd(const char *cmd, rt_uint32_t timeout, char **extra);

/* 基础AT功能 */
esp8266_err_t esp8266_test(void);
esp8266_err_t esp8266_rst(void);
esp8266_err_t esp8266_set_mode(rt_uint8_t mode); /* 1:STA 2:AP 3:STA+AP */
esp8266_err_t esp8266_connect_wifi(const char *ssid, const char *password);
esp8266_err_t esp8266_disconnect_wifi(void);
esp8266_err_t esp8266_get_ip(char *ip_buf, rt_size_t buf_len);

/* MQTT功能 */
esp8266_err_t esp8266_mqtt_usercfg(rt_uint8_t link_id, const char *username, const char *password);
esp8266_err_t esp8266_mqtt_ClientIdcfg(rt_uint8_t link_id, const char *client_id);
esp8266_err_t esp8266_mqtt_connect(rt_uint8_t link_id, const char *host,
                                   rt_uint16_t port, rt_uint8_t keepalive);
esp8266_err_t esp8266_mqtt_disconnect(rt_uint8_t link_id);
esp8266_err_t esp8266_mqtt_subscribe(rt_uint8_t link_id, const char *topic, rt_uint8_t qos);
esp8266_err_t esp8266_mqtt_publish(rt_uint8_t link_id, const char *topic, 
                                  const char *payload, rt_uint8_t qos, rt_uint8_t retain);
void esp8266_set_mqtt_msg_cb(mqtt_msg_cb_t cb);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_ESP8266_H__ */