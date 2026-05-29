#include "sensor_collector.h"
#include "data_center.h"
#include "bsp_ph_sensor.h" // 提供 PH_SENSOR_CTRL_SET_TEMP
#include <drivers/sensor_v2.h>

#define DBG_TAG "sensor.collector"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>
static rt_uint8_t accuracy_arg __attribute__((aligned(16)));

/* 线程配置 */
#define COLLECTOR_THREAD_STACK_SIZE 1024
#define COLLECTOR_THREAD_PRIORITY 10
#define COLLECTOR_THREAD_TIMESLICE 10
#define COLLECT_INTERVAL_MS 1000



static rt_thread_t collector_tid = RT_NULL;
static rt_sensor_t turb_sensor, ph_sensor, temp_sensor, ph_temp_sensor;

static void collector_thread_entry(void *parameter)
{
    struct rt_sensor_data data;
    float temperature = 25.0f, ph_temp = 25.0f;
    rt_uint8_t accuracy_req;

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
    /* 同步硬件精度为数据中心初始值（上电默认最低精度） */
    if (temp_sensor)
    {
        rt_uint8_t init_acc = data_center_get_ds18b20_accuracy();
        rt_device_control((rt_device_t)temp_sensor, RT_SENSOR_CTRL_SET_ACCURACY_MODE, &accuracy_arg);
    }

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

        /* 读取DS18B20温度（主温度，作为pH补偿首选） */
        if (temp_sensor && temp_sensor->ops->fetch_data(temp_sensor, &data, 1) == 1)
        {
            temperature = data.data.temp;
            data_center_set_temperature(temperature);
            ph_temp = temperature; // 首选DS18B20温度
        }
        else
        {
            LOG_E("Read DS18B20 failed");
            data_center_set_sensor_status(RT_FALSE);
            // DS18B20失败，尝试NTC备选
            if (ph_temp_sensor && ph_temp_sensor->ops->fetch_data(ph_temp_sensor, &data, 1) == 1)
            {
                ph_temp = data.data.temp;
            }
            else
            {
                ph_temp = 25.0f; // 都失败使用默认值
            }
        }

        // /* 读取PH温度补偿（NTC） 该处为原NTC优先逻辑，注释意味移除禁用这些*/
        // if (ph_temp_sensor && ph_temp_sensor->ops->fetch_data(ph_temp_sensor, &data, 1) == 1)
        // {
        //     ph_temp = data.data.temp;
        // }
        // else
        // {
        //     ph_temp = temperature;
        // }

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