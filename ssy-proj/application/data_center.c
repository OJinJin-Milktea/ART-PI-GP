#include "data_center.h"

#include <string.h>

#define DBG_TAG "data.center"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* 全局数据实例 */
static device_data_t g_device_data;
static rt_mutex_t g_data_mutex;

/**
 * @brief  初始化数据中心（加载Flash中的阈值）
 */
rt_err_t data_center_init(void)
{
    g_data_mutex = rt_mutex_create("data_mutex", RT_IPC_FLAG_FIFO);
    if (g_data_mutex == RT_NULL)
    {
        LOG_E("Failed to create data mutex");
        return -RT_ERROR;
    }

    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    memset(&g_device_data, 0, sizeof(device_data_t));
    g_device_data.sensor_ok = RT_FALSE;
    g_device_data.wifi_ok = RT_FALSE;
    g_device_data.mqtt_ok = RT_FALSE;
    g_device_data.turb_high = 1500.0f;
    g_device_data.ph_low = 6.5f;
    g_device_data.ph_high = 8.5f;
    g_device_data.temp_low = 0.0f;
    g_device_data.temp_high = 40.0f;
    g_device_data.alarm_turb = RT_FALSE;
    g_device_data.alarm_ph = RT_FALSE;
    g_device_data.alarm_temp = RT_FALSE;
    g_device_data.buzzer_muted_turb = RT_FALSE;
    g_device_data.buzzer_muted_ph = RT_FALSE;
    g_device_data.buzzer_muted_temp = RT_FALSE;
    g_device_data.buzzer_muted_global = RT_FALSE;
    g_device_data.ds18b20_accuracy = RT_SENSOR_MODE_ACCURACY_LOW;
    g_device_data.ds18b20_accuracy_req = 0xFF;
    g_device_data.ds18b20_accuracy_pending = RT_FALSE;
    rt_mutex_release(g_data_mutex);

    LOG_I("Data center initialized");
    return RT_EOK;
}

/* 写传感器值 */
void data_center_set_turbidity(float value)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.turbidity = value;
    g_device_data.last_sensor_update = rt_tick_get();
    rt_mutex_release(g_data_mutex);
}
void data_center_set_temperature(float value)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.temperature = value;
    g_device_data.last_sensor_update = rt_tick_get();
    rt_mutex_release(g_data_mutex);
}
void data_center_set_ph(float value)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.ph = value;
    g_device_data.last_sensor_update = rt_tick_get();
    rt_mutex_release(g_data_mutex);
}
void data_center_set_tds(float value)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.tds = value;
    g_device_data.last_sensor_update = rt_tick_get();
    rt_mutex_release(g_data_mutex);
}
/*DS18B20读写 */
void data_center_set_ds18b20_accuracy(rt_uint8_t accuracy)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.ds18b20_accuracy = accuracy;
    rt_mutex_release(g_data_mutex);
}

rt_uint8_t data_center_get_ds18b20_accuracy(void)
{
    rt_uint8_t acc;
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    acc = g_device_data.ds18b20_accuracy;
    rt_mutex_release(g_data_mutex);
    return acc;
}
void data_center_request_ds18b20_accuracy(rt_uint8_t accuracy) {
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.ds18b20_accuracy_req = accuracy;
    g_device_data.ds18b20_accuracy_pending = RT_TRUE;
    rt_mutex_release(g_data_mutex);
}
rt_bool_t data_center_apply_accuracy_request(rt_uint8_t *new_accuracy)
{
    rt_bool_t applied = RT_FALSE;
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    if (g_device_data.ds18b20_accuracy_pending) {
        g_device_data.ds18b20_accuracy = g_device_data.ds18b20_accuracy_req;
        g_device_data.ds18b20_accuracy_pending = RT_FALSE;
        applied = RT_TRUE;
        if (new_accuracy) *new_accuracy = g_device_data.ds18b20_accuracy;
    }
    rt_mutex_release(g_data_mutex);
    return applied;
}

/* 系统状态 */
void data_center_set_sensor_status(rt_bool_t s)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.sensor_ok = s;
    rt_mutex_release(g_data_mutex);
}
void data_center_set_wifi_status(rt_bool_t s)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.wifi_ok = s;
    rt_mutex_release(g_data_mutex);
}
void data_center_set_mqtt_status(rt_bool_t s)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.mqtt_ok = s;
    rt_mutex_release(g_data_mutex);
}
void data_center_increment_publish_cnt(void)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.publish_cnt++;
    g_device_data.last_publish_time = rt_tick_get();
    rt_mutex_release(g_data_mutex);
}
void data_center_increment_error_cnt(void)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.error_cnt++;
    rt_mutex_release(g_data_mutex);
}

/* 报警标志 */
void data_center_set_alarm(rt_bool_t turb, rt_bool_t ph, rt_bool_t temp)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.alarm_turb = turb;
    g_device_data.alarm_ph = ph;
    g_device_data.alarm_temp = temp;
    rt_mutex_release(g_data_mutex);
}

/* 阈值读写 */
void data_center_get_thresholds(float *turb_high, float *ph_low, float *ph_high, float *temp_low, float *temp_high)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    *turb_high = g_device_data.turb_high;
    *ph_low = g_device_data.ph_low;
    *ph_high = g_device_data.ph_high;
    *temp_low = g_device_data.temp_low;
    *temp_high = g_device_data.temp_high;
    rt_mutex_release(g_data_mutex);
}
void data_center_set_thresholds(float turb_high, float ph_low, float ph_high, float temp_low, float temp_high)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.turb_high = turb_high;
    g_device_data.ph_low = ph_low;
    g_device_data.ph_high = ph_high;
    g_device_data.temp_low = temp_low;
    g_device_data.temp_high = temp_high;
    rt_mutex_release(g_data_mutex);
    /* 持久化到Flash（调用storage模块） */

    // save_thresholds_to_flash(...);
}

void data_center_set_muted_turb(rt_bool_t muted)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.buzzer_muted_turb = muted;
    rt_mutex_release(g_data_mutex);
}
void data_center_set_muted_ph(rt_bool_t muted)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.buzzer_muted_ph = muted;
    rt_mutex_release(g_data_mutex);
}
void data_center_set_muted_temp(rt_bool_t muted)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.buzzer_muted_temp = muted;
    rt_mutex_release(g_data_mutex);
}
void data_center_set_muted_global(rt_bool_t muted)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.buzzer_muted_global = muted;
    rt_mutex_release(g_data_mutex);
}
/* 判断蜂鸣器是否应响（未被静音且报警存在） */
rt_bool_t data_center_is_buzzer_active(rt_uint8_t sensor_type)
{
    rt_bool_t active = RT_FALSE;
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);

    if (g_device_data.buzzer_muted_global)
    {
        active = RT_FALSE;
    }
    else
    {
        switch (sensor_type)
        {
        case 0:
            active = g_device_data.alarm_turb && !g_device_data.buzzer_muted_turb;
            break;
        case 1:
            active = g_device_data.alarm_ph && !g_device_data.buzzer_muted_ph;
            break;
        case 2:
            active = g_device_data.alarm_temp && !g_device_data.buzzer_muted_temp;
            break;
        default:
            active = RT_FALSE;
            break;
        }
    }
    rt_mutex_release(g_data_mutex);
    return active;
}

/* 批量获取 */
void data_center_get_all(device_data_t *out_data)
{
    RT_ASSERT(out_data != RT_NULL);
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    memcpy(out_data, &g_device_data, sizeof(device_data_t));
    rt_mutex_release(g_data_mutex);
}
