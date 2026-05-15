#include "data_center.h"
#include <string.h>

#define DBG_TAG "data.center"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* 全局数据实例（仅本文件可见，外部只能通过接口访问） */
static device_data_t g_device_data;
static rt_mutex_t g_data_mutex; /* 数据读写互斥锁 */

/**
 * @brief  初始化数据中心
 * @retval RT_EOK: 成功; 其他: 失败
 */
rt_err_t data_center_init(void)
{
    /* 创建互斥锁 */
    g_data_mutex = rt_mutex_create("data_mutex", RT_IPC_FLAG_FIFO);
    if (g_data_mutex == RT_NULL) {
        LOG_E("Failed to create data mutex");
        return -RT_ERROR;
    }

    /* 初始化默认值 */
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    memset(&g_device_data, 0, sizeof(device_data_t));
    g_device_data.sensor_ok = RT_FALSE;
    g_device_data.wifi_ok = RT_FALSE;
    g_device_data.mqtt_ok = RT_FALSE;
    rt_mutex_release(g_data_mutex);

    LOG_I("Data center initialized successfully");
    return RT_EOK;
}

/* ========== 传感器数据写接口 ========== */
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

/* ========== 系统状态写接口 ========== */
void data_center_set_sensor_status(rt_bool_t status)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.sensor_ok = status;
    rt_mutex_release(g_data_mutex);
}

void data_center_set_wifi_status(rt_bool_t status)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.wifi_ok = status;
    rt_mutex_release(g_data_mutex);
}

void data_center_set_mqtt_status(rt_bool_t status)
{
    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    g_device_data.mqtt_ok = status;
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

/* ========== 批量读接口 ========== */
void data_center_get_all(device_data_t *out_data)
{
    RT_ASSERT(out_data != RT_NULL);

    rt_mutex_take(g_data_mutex, RT_WAITING_FOREVER);
    memcpy(out_data, &g_device_data, sizeof(device_data_t));
    rt_mutex_release(g_data_mutex);
}

