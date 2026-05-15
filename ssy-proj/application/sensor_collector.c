#include "sensor_collector.h"
#include "data_center.h"
#include <drivers/sensor_v2.h>

#define DBG_TAG "sensor.collector"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* 线程配置 */
#define COLLECTOR_THREAD_STACK_SIZE 1024
#define COLLECTOR_THREAD_PRIORITY 10
#define COLLECTOR_THREAD_TIMESLICE 10
#define COLLECT_INTERVAL_MS 1000 /* 1秒采集一次 */

/* 传感器设备名称（与你注册的一致） */
#define TURBIDITY_SENSOR_NAME "du-tsw30"

static rt_thread_t collector_tid = RT_NULL;
static rt_sensor_t turbidity_sensor = RT_NULL;

/**
 * @brief  数据采集线程入口
 */
static void collector_thread_entry(void *parameter)
{
    struct rt_sensor_data sensor_data;
    rt_ssize_t ret;

    data_center_init();

    /* 打开浊度传感器 */
    turbidity_sensor = (rt_sensor_t)rt_device_find(TURBIDITY_SENSOR_NAME);
    if (turbidity_sensor == RT_NULL)
    {
        LOG_E("Turbidity sensor %s not found", TURBIDITY_SENSOR_NAME);
        data_center_set_sensor_status(RT_FALSE);
        return;
    }

    if (rt_device_open((rt_device_t)turbidity_sensor, RT_DEVICE_FLAG_RDONLY) != RT_EOK)
    {
        LOG_E("Failed to open turbidity sensor");
        data_center_set_sensor_status(RT_FALSE);
        return;
    }

    LOG_I("Sensor collector started, collecting every %dms", COLLECT_INTERVAL_MS);
    data_center_set_sensor_status(RT_TRUE);

    while (1)
    {
        /* 读取浊度数据 */
        ret = turbidity_sensor->ops->fetch_data(turbidity_sensor, &sensor_data, 1);
        // ret = rt_sensor_fetch_data(turbidity_sensor, &sensor_data, 1);
        if (ret == 1)
        {
            /* 更新到数据中心 */
            data_center_set_turbidity(sensor_data.data.dust);
            data_center_set_sensor_status(RT_TRUE);
            LOG_D("Turbidity: %.1f NTU", sensor_data.data.dust);
        }
        else
        {
            LOG_E("Failed to read turbidity sensor, ret: %d", ret);
            data_center_set_sensor_status(RT_FALSE);
            data_center_increment_error_cnt();
        }

        /* 休眠到下一个采集周期 */
        rt_thread_mdelay(COLLECT_INTERVAL_MS);
    }
}

/**
 * @brief  初始化数据采集线程
 */
int sensor_collector_init(void)
{
    collector_tid = rt_thread_create(
        "sensor_collect",
        collector_thread_entry,
        RT_NULL,
        COLLECTOR_THREAD_STACK_SIZE,
        COLLECTOR_THREAD_PRIORITY,
        COLLECTOR_THREAD_TIMESLICE);

    if (collector_tid != RT_NULL)
    {
        rt_thread_startup(collector_tid);
        LOG_I("Sensor collector thread created successfully");
        return RT_EOK;
    }
    else
    {
        LOG_E("Failed to create sensor collector thread");
        return -RT_ERROR;
    }
}

/* 自动初始化 */
// INIT_APP_EXPORT(sensor_collector_init);