#include "bsp_tsw30.h"

// 必须放在 #include <rtdbg.h> 之前
#define DBG_TAG "sensor.tsw30"

#ifdef BSP_USING_TSW30_DEBUG
#define DBG_LVL DBG_LOG
#else
#define DBG_LVL DBG_ERROR
#endif
#include <rtdbg.h>

/* ==================== 全局设备指针（解决多通道冲突） ==================== */
static struct tsw30_device *g_tsw30_dev = RT_NULL;

/* ==================== 私有数据结构定义 ==================== */
struct tsw30_device
{
    struct rt_sensor_device sensor;
    rt_adc_device_t         adc_dev;  
    rt_uint8_t              adc_ch;
    
    /* 校准参数 */
    rt_sensor_float_t       volt_clear;
    rt_sensor_float_t       volt_turbid;
    rt_sensor_float_t       ntu_clear;
    rt_sensor_float_t       ntu_turbid;
};

/* ==================== 内部辅助函数 ==================== */
static rt_sensor_float_t _read_adc_voltage(struct tsw30_device *dev)
{
    rt_uint32_t adc_raw = rt_adc_read(dev->adc_dev, dev->adc_ch);
    /* 16位 ADC, 3.3V 参考电压 */
    return (rt_sensor_float_t)adc_raw * 3.3f / 65535.0f;
}

static rt_sensor_float_t _voltage_to_ntu(struct tsw30_device *dev, rt_sensor_float_t volt)
{
    if (dev->volt_turbid == dev->volt_clear) return 0.0f;

    /* 线性映射：电压越高 -> 浊度越低 */
    rt_sensor_float_t ntu = ((volt - dev->volt_clear) * (dev->ntu_turbid - dev->ntu_clear)) 
                            / (dev->volt_turbid - dev->volt_clear) + dev->ntu_clear;
    
    /* 范围限制 */
    if (ntu < dev->ntu_clear) ntu = dev->ntu_clear;
    if (ntu > dev->ntu_turbid) ntu = dev->ntu_turbid;
    
    return ntu;
}

/* ==================== Sensor 框架适配层 ==================== */
static rt_ssize_t tsw30_sensor_fetch_data(rt_sensor_t sensor, rt_sensor_data_t buf, rt_size_t len)
{
    /* 使用全局指针访问设备 */
    struct tsw30_device *dev = g_tsw30_dev;
    rt_sensor_data_t data = buf;
    rt_sensor_float_t voltage, ntu;

    if (buf == RT_NULL || len < 1) return -RT_ERROR;

    voltage = _read_adc_voltage(dev);
    ntu = _voltage_to_ntu(dev, voltage);

    data->timestamp = rt_sensor_get_ts();
    data->type = RT_SENSOR_TYPE_DUST;
    data->data.dust = ntu; /* 存放 NTU 值 */

    LOG_D("Volt: %.3fV | NTU: %.1f", voltage, ntu);
    return 1;
}

static rt_err_t tsw30_control(rt_sensor_t sensor, int cmd, void *arg)
{
    /* 使用全局指针访问设备 */
    struct tsw30_device *dev = g_tsw30_dev;
    rt_err_t ret = RT_EOK;

    switch (cmd)
    {
    case RT_SENSOR_CTRL_GET_ID:
        *(rt_uint32_t *)arg = 0x30;
        break;
        
    case RT_SENSOR_CTRL_SELF_TEST:
        if (_read_adc_voltage(dev) <= 3.3f) ret = RT_EOK;
        else ret = -RT_ERROR;
        break;

    case RT_SENSOR_CTRL_SOFT_RESET:
        /* 恢复默认出厂线性假设 (3.3V=清水, 0V=浑水) */
        dev->volt_clear = 3.3f;
        dev->volt_turbid = 0.0f;
        dev->ntu_clear = 0.0f;
        dev->ntu_turbid = 3000.0f;
        LOG_I("Calibration reset to factory defaults.");
        break;

    case TSW30_CTRL_SET_CALIB_CLEAR:
        dev->volt_clear = _read_adc_voltage(dev); 
        if (arg != RT_NULL) dev->ntu_clear = *(rt_sensor_float_t *)arg;
        else dev->ntu_clear = 0.0f;
        LOG_I("Calibrated [Clear]: Volt=%.3f, NTU=%.1f", dev->volt_clear, dev->ntu_clear);
        break;
        
    case TSW30_CTRL_SET_CALIB_TURBID:
        dev->volt_turbid = _read_adc_voltage(dev);
        if (arg != RT_NULL) dev->ntu_turbid = *(rt_sensor_float_t *)arg;
        else dev->ntu_turbid = 3000.0f;
        LOG_I("Calibrated [Turbid]: Volt=%.3f, NTU=%.1f", dev->volt_turbid, dev->ntu_turbid);
        break;

    default:
        ret = -RT_ENOSYS;
        break;
    }
    return ret;
}

static struct rt_sensor_ops _tsw30_ops = {
    .fetch_data = tsw30_sensor_fetch_data,
    .control    = tsw30_control,
};

/* ==================== 初始化与配置层 ==================== */
int tsw30_init(void)
{
    struct tsw30_device *dev;
    rt_err_t ret;

    /* 1. 分配内存 */
    dev = (struct tsw30_device *)rt_calloc(1, sizeof(struct tsw30_device));
    if (dev == RT_NULL)
    {
        LOG_E("Memory allocation failed");
        return -RT_ENOMEM;
    }

    /* 保存到全局指针 */
    g_tsw30_dev = dev;

    /* 2. 查找并使能 ADC */
    dev->adc_dev = (rt_adc_device_t)rt_device_find(TSW30_ADC_DEV_NAME);
    if (dev->adc_dev == RT_NULL)
    {
        LOG_E("ADC device %s not found!", TSW30_ADC_DEV_NAME);
        rt_free(dev);
        return -RT_ERROR;
    }
    
    dev->adc_ch = TSW30_ADC_CHANNEL;
    ret = rt_adc_enable(dev->adc_dev, dev->adc_ch);
    if (ret != RT_EOK)
    {
        LOG_E("ADC channel %d enable failed!", dev->adc_ch);
        rt_free(dev);
        return ret;
    }

    /* 3. 加载默认校准参数 */
    dev->volt_clear = 3.3f;
    dev->volt_turbid = 0.0f;
    dev->ntu_clear = 0.0f;
    dev->ntu_turbid = 3000.0f;

    /* 4. 填充 Sensor Info */
    dev->sensor.info.type = RT_SENSOR_TYPE_DUST;
    dev->sensor.info.vendor = RT_SENSOR_VENDOR_UNKNOWN;
    dev->sensor.info.name = "tsw30";
    dev->sensor.info.unit = RT_SENSOR_UNIT_NONE;
    dev->sensor.info.intf_type = 0;
    
    dev->sensor.info.mode = 0;
    RT_SENSOR_MODE_SET_POWER(dev->sensor.info.mode, RT_SENSOR_MODE_POWER_MEDIUM);
    RT_SENSOR_MODE_SET_FETCH(dev->sensor.info.mode, RT_SENSOR_MODE_FETCH_POLLING);

    dev->sensor.info.fifo_max = 0;
    dev->sensor.info.acquire_min = 100;
    dev->sensor.info.accuracy.resolution = 1.0f;
    dev->sensor.info.accuracy.error = 50.0f;
    dev->sensor.info.scale.range_min = 0.0f;
    dev->sensor.info.scale.range_max = 3000.0f;

    /* 5. 填充 Sensor Config */
    dev->sensor.config.intf.dev_name = (char *)TSW30_ADC_DEV_NAME;
    dev->sensor.config.intf.arg = (void*)(rt_uint32_t)dev->adc_ch;
    dev->sensor.config.irq_pin.pin = -1;

    /* 6. 绑定与注册（仅传递通道号） */
    dev->sensor.ops = &_tsw30_ops;
    dev->sensor.parent.user_data = RT_NULL;

    ret = rt_hw_sensor_register(&dev->sensor, dev->sensor.info.name, RT_DEVICE_FLAG_RDONLY, 
                                (void *)(rt_uint32_t)dev->adc_ch);
    if (ret != RT_EOK)
    {
        LOG_E("Sensor register failed, err: %d", ret);
        rt_adc_disable(dev->adc_dev, dev->adc_ch);
        rt_free(dev);
        return ret;
    }

    LOG_I("TSW30 init success! (ADC: %s, Ch: %d)", TSW30_ADC_DEV_NAME, TSW30_ADC_CHANNEL);
    return RT_EOK;
}

/* 自动初始化 (仅在 Kconfig 勾选时编译) */
#if defined(BSP_USING_TSW30)
INIT_DEVICE_EXPORT(tsw30_init);
#endif