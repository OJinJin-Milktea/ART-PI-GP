#include "sensor_collector.h"
#include "data_center.h"
#include "bsp_ph_sensor.h" // 提供 PH_SENSOR_CTRL_SET_TEMP
#include <drivers/sensor_v2.h>

#define DBG_TAG "sensor.collector"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* 线程配置 */
#define COLLECTOR_THREAD_STACK_SIZE 1024
#define COLLECTOR_THREAD_PRIORITY 10
#define COLLECTOR_THREAD_TIMESLICE 10
#define COLLECT_INTERVAL_MS 1000

/* 传感器设备名称 */
#define TURBIDITY_SENSOR_NAME "du-tsw30"
#define PH_SENSOR_NAME "Noneph0"
#define TEMP_SENSOR_NAME "tm-ds18b20" /* 使用DS18B20作为主温度 */
#define PH_TEMP_SENSOR_NAME "tm-pht0" /* 用于PH温度补偿 */

static rt_thread_t collector_tid = RT_NULL;
static rt_sensor_t turb_sensor, ph_sensor, temp_sensor, ph_temp_sensor;

static void collector_thread_entry(void *parameter)
{
    struct rt_sensor_data data;
    float temperature = 25.0f, ph_temp = 25.0f;

    /* 打开传感器 */
    turb_sensor = (rt_sensor_t)rt_device_find(TURBIDITY_SENSOR_NAME);
    ph_sensor = (rt_sensor_t)rt_device_find(PH_SENSOR_NAME);
    temp_sensor = (rt_sensor_t)rt_device_find(TEMP_SENSOR_NAME);
    ph_temp_sensor = (rt_sensor_t)rt_device_find(PH_TEMP_SENSOR_NAME);

    if (turb_sensor)
        rt_device_open((rt_device_t)turb_sensor, RT_DEVICE_FLAG_RDONLY);
    else
        LOG_E("Turbidity sensor not found");
    if (ph_sensor)
        rt_device_open((rt_device_t)ph_sensor, RT_DEVICE_FLAG_RDONLY);
    else
        LOG_E("PH sensor not found");
    if (temp_sensor)
        rt_device_open((rt_device_t)temp_sensor, RT_DEVICE_FLAG_RDONLY);
    else
        LOG_E("DS18B20 not found");
    if (ph_temp_sensor)
        rt_device_open((rt_device_t)ph_temp_sensor, RT_DEVICE_FLAG_RDONLY);
    else
        LOG_W("PH temp sensor not found (NTC)");

    data_center_set_sensor_status((turb_sensor && ph_sensor && temp_sensor) ? RT_TRUE : RT_FALSE);

    while (1)
    {
        /* 读取浊度 */
        if (turb_sensor && turb_sensor->ops->fetch_data(turb_sensor, &data, 1) == 1)
        {
            data_center_set_turbidity(data.data.dust);
        }
        else
        {
            LOG_E("Read turbidity failed");
            data_center_set_sensor_status(RT_FALSE);
        }

        /* 读取DS18B20温度 */
        if (temp_sensor && temp_sensor->ops->fetch_data(temp_sensor, &data, 1) == 1)
        {
            temperature = data.data.temp;
            data_center_set_temperature(temperature);
        }
        else
        {
            LOG_E("Read DS18B20 failed");
            data_center_set_sensor_status(RT_FALSE);
        }

        /* 读取PH温度补偿（NTC） */
        if (ph_temp_sensor && ph_temp_sensor->ops->fetch_data(ph_temp_sensor, &data, 1) == 1)
        {
            ph_temp = data.data.temp;
        }
        else
        {
            ph_temp = temperature;
        } /* 补偿失败则使用DS18B20温度 */

        /* 设置PH传感器温度补偿值（通过Sensor控制接口） */
        if (ph_sensor)
        {
            ph_sensor->ops->control(ph_sensor, PH_SENSOR_CTRL_SET_TEMP, &ph_temp);
        }

        /* 读取PH */
        if (ph_sensor && ph_sensor->ops->fetch_data(ph_sensor, &data, 1) == 1)
        {
            data_center_set_ph(data.data.iaq); /* PH值存储在iaq字段 */
        }
        else
        {
            LOG_E("Read PH failed");
            data_center_set_sensor_status(RT_FALSE);
        }

        /* 每1秒循环 */
        rt_thread_mdelay(COLLECT_INTERVAL_MS);
    }
}

int sensor_collector_init(void)
{
    collector_tid = rt_thread_create(
        "sensor_collect",
        collector_thread_entry,
        RT_NULL,
        COLLECTOR_THREAD_STACK_SIZE,
        COLLECTOR_THREAD_PRIORITY,
        COLLECTOR_THREAD_TIMESLICE);
    if (collector_tid)
    {
        rt_thread_startup(collector_tid);
        return RT_EOK;
    }
    return -RT_ERROR;
}