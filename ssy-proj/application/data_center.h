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
    float turbidity;
    float temperature;
    float ph;
    float tds;

    /* ========== 系统状态 ========== */
    rt_bool_t sensor_ok;
    rt_bool_t wifi_ok;
    rt_bool_t mqtt_ok;
    uint32_t publish_cnt;
    uint32_t error_cnt;

    /* ========== 时间戳 ========== */
    rt_tick_t last_sensor_update;
    rt_tick_t last_publish_time;

    /* ========== 报警阈值 ========== */
    float turb_high;
    float ph_low, ph_high;
    float temp_low, temp_high;

    /* ========== 报警标志 ========== */
    rt_bool_t alarm_turb;
    rt_bool_t alarm_ph;
    rt_bool_t alarm_temp;

    /* ========== 静音标志（三击确认后置位，解除报警后自动清除） ========== */
    rt_bool_t buzzer_muted_turb;   // 浊度报警静音
    rt_bool_t buzzer_muted_ph;     // pH报警静音
    rt_bool_t buzzer_muted_temp;   // 温度报警静音
    rt_bool_t buzzer_muted_global; // 全局静音（一键关闭所有蜂鸣器）

    /* DS18B20 精度相关 */
    rt_uint8_t ds18b20_accuracy;          // 当前实际精度
    rt_uint8_t ds18b20_accuracy_req;      // 请求精度（0xFF 表示无请求）
    rt_bool_t  ds18b20_accuracy_pending;  // 是否有待处理的精度更改请求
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

/* ========== 报警与阈值接口 ========== */
void data_center_set_alarm(rt_bool_t turb, rt_bool_t ph, rt_bool_t temp);
void data_center_get_thresholds(float *turb_high, float *ph_low, float *ph_high, float *temp_low, float *temp_high);
void data_center_set_thresholds(float turb_high, float ph_low, float ph_high, float temp_low, float temp_high);

/* ========== 静音控制接口 ========== */
void data_center_set_muted_turb(rt_bool_t muted);
void data_center_set_muted_ph(rt_bool_t muted);
void data_center_set_muted_temp(rt_bool_t muted);
void data_center_set_muted_global(rt_bool_t muted);
rt_bool_t data_center_is_buzzer_active(rt_uint8_t sensor_type); // 0=turb,1=ph,2=temp

/* ========== 批量读接口 ========== */
void data_center_get_all(device_data_t *out_data);

/* DS18B20 精度接口 */
void data_center_set_ds18b20_accuracy(rt_uint8_t accuracy);
rt_uint8_t data_center_get_ds18b20_accuracy(void);
void data_center_request_ds18b20_accuracy(rt_uint8_t accuracy);  // 供按键线程请求新精度


#ifdef __cplusplus
}
#endif

#endif /* __DATA_CENTER_H__ */