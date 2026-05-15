#ifndef __DATA_CENTER_H__
#define __DATA_CENTER_H__

#include <rtthread.h>
#include <rtdevice.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 全局设备数据模型 */
typedef struct {
    /* ========== 传感器数据 ========== */
    float turbidity;      /* 浊度(NTU) */
    float temperature;    /* 水温(℃) */
    float ph;             /* pH值 */
    float tds;            /* TDS值(mg/L) */

    /* ========== 系统状态 ========== */
    rt_bool_t sensor_ok;  /* 传感器采集是否正常 */
    rt_bool_t wifi_ok;    /* WiFi是否连接 */
    rt_bool_t mqtt_ok;    /* MQTT是否连接 */
    uint32_t publish_cnt; /* 已成功发布消息数 */
    uint32_t error_cnt;   /* 累计错误次数 */

    /* ========== 时间戳 ========== */
    rt_tick_t last_sensor_update; /* 最后一次传感器数据更新时间 */
    rt_tick_t last_publish_time;  /* 最后一次成功发布时间 */
} device_data_t;

/* ========== 初始化接口 ========== */
rt_err_t data_center_init(void);

/* ========== 传感器数据写接口 ========== */
void data_center_set_turbidity(float value);
void data_center_set_temperature(float value);
void data_center_set_ph(float value);
void data_center_set_tds(float value);

/* ========== 系统状态写接口 ========== */
void data_center_set_sensor_status(rt_bool_t status);
void data_center_set_wifi_status(rt_bool_t status);
void data_center_set_mqtt_status(rt_bool_t status);
void data_center_increment_publish_cnt(void);
void data_center_increment_error_cnt(void);

/* ========== 批量读接口（最常用） ========== */
void data_center_get_all(device_data_t *out_data);

#ifdef __cplusplus
}
#endif

#endif /* __DATA_CENTER_H__ */