#include "bsp_ds18b20.h"

/* 线程通用配置 */
#define TM_THREAD_STACK_SIZE (1024)
#define TM_THREAD_PRIORITY (RT_THREAD_PRIORITY_MAX - 2)
#define TM_THREAD_TIMESLICE (10)
#define TM_THREAD_NAME "TM_task"


/* 线程句柄静态定义，仅本文件可见，符合封装性要求，避免全局污染 */
static rt_thread_t TM_tid = RT_NULL;
void read_temp_example(void)
{
    /* 1. 查找设备 */
    rt_sensor_t sensor = rt_sensor_device_find("ds18b20");
    
    if (sensor)
    {
        struct rt_sensor_data data;
        
        /* 2. 读取数据（框架内部会自动调用 ops->fetch_data） */
        if (sensor->ops->fetch_data(sensor, &data, 1) > 0)
        {
            rt_kprintf("Temp: %.3f\n", data.data.temp);
        }
    }
    else
    {
        rt_kprintf("DS18B20 sensor register failed, err: %d", sensor);
    }
}
/**
 * @brief  TM线程入口函数，仅负责TM闪烁的业务逻辑
 * @param  parameter: 线程入口参数，无业务参数时传RT_NULL
 * @retval 无
 */
static void TM_thread_entry(void *parameter)
{
    /* 线程主循环，常驻执行，符合RT-Thread线程设计规范 */
    while (1)
    {

			
       read_temp_example();
       rt_thread_mdelay(500);
    }
}

/**
 * @brief  TM线程初始化函数，负责硬件初始化和线程创建
 * @note   遵循RT-Thread自动初始化规范，通过INIT_APP_EXPORT自动执行
 * @retval RT_EOK: 初始化成功; -RT_ERROR: 线程创建失败
 */
int TM_thread_init(void)
{

    TM_tid = rt_thread_create(
        TM_THREAD_NAME,
        TM_thread_entry,
        RT_NULL,
        TM_THREAD_STACK_SIZE,
        TM_THREAD_PRIORITY,
        TM_THREAD_TIMESLICE);
    /* 线程创建结果校验，增强代码健壮性，符合RT-Thread错误处理规范 */
    if (TM_tid != RT_NULL)
    {
        /* 启动线程，将线程加入就绪队列，等待系统调度 */
        rt_thread_startup(TM_tid);
        rt_kprintf("[TM] Thread create success!\n");
        return RT_EOK;
    }
    else
    {
        rt_kprintf("[TM] Thread create failed!\n");
        return -RT_ERROR;
    }
}

/* 导出到应用层自动初始化，执行顺序：组件初始化 → 本函数 → main线程 */

//INIT_APP_EXPORT(TM_thread_init);