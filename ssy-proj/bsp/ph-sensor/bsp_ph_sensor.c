#include "bsp_ph_sensor.h"

// 必须放在 #include <rtdbg.h> 之前
#define DBG_TAG "sensor.ph"

#ifdef BSP_USING_PH_SENSOR_DEBUG
#define DBG_LVL DBG_LOG
#else
#define DBG_LVL DBG_ERROR
#endif
#include <rtdbg.h>
#define VOLT_PH4 1.99f
#define VOLT_PH7 1.64f
/* ==================== 全局设备指针（解决多通道冲突） ==================== */
static struct ph_sensor_device *g_ph_dev = RT_NULL;

/* ==================== 私有数据结构定义 ==================== */
struct ph_sensor_device
{
    struct rt_sensor_device sensor;
    rt_adc_device_t adc_dev;
    rt_uint8_t adc_ch;

    /* 校准参数 (两点校准法) */
    rt_sensor_float_t volt_ph4; /* PH4.00时的电压值(V) */
    rt_sensor_float_t volt_ph7; /* PH7.00时的电压值(V) */

    /* 温度补偿参数 */
    rt_sensor_float_t temperature; /* 当前环境温度(℃) */
    rt_bool_t temp_comp_enable;    /* 温度补偿使能 */
};

/* ==================== 内部辅助函数 ==================== */
static rt_sensor_float_t _read_adc_voltage(struct ph_sensor_device *dev)
{
    rt_uint32_t adc_raw = rt_adc_read(dev->adc_dev, dev->adc_ch);
    /* 16位 ADC, 3.3V 参考电压
     * 注意：如果你的ADC参考电压不是3.3V，请修改此处
     */
    return (rt_sensor_float_t)adc_raw * 3.3f / 65535.0f;
}

static rt_sensor_float_t _voltage_to_ph(struct ph_sensor_device *dev, rt_sensor_float_t volt)
{
    rt_sensor_float_t ph;

    /* 两点线性校准计算 */
    if (dev->volt_ph7 == dev->volt_ph4)
    {
        /* 使用出厂默认值 (25℃标准值)
         * PH7 = 3.000V, PH4 = 3.5325V
         * 用分压电阻加跟随器转为3.3v时，则默认值对应1.9886和2.3394
         * 若想精准，开机做下校准，记录下校准电压值，来这里改就行
         * 斜率 = (4-7)/(3.5325-3.000) = -5.6338 pH/V
         */
        ph = 7.0f - (volt - 1.9886f) * 8.508f;
    }
    else
    {
        /* 计算斜率：每伏变化对应的PH值 */
        rt_sensor_float_t slope = (4.0f - 7.0f) / (dev->volt_ph4 - dev->volt_ph7);
        ph = 7.0f + (volt - dev->volt_ph7) * slope;
    }

    /* 温度补偿 (0.003PH/℃) */
    if (dev->temp_comp_enable)
    {
        ph += (dev->temperature - 25.0f) * 0.003f;
    }

    /* 范围限制 0-14 */
    if (ph < 0.0f)
        ph = 0.0f;
    if (ph > 14.0f)
        ph = 14.0f;

    return ph;
}

/* ==================== Sensor 框架适配层 ==================== */
static rt_ssize_t ph_sensor_fetch_data(rt_sensor_t sensor, rt_sensor_data_t buf, rt_size_t len)
{
    /* 使用全局指针访问设备 */
    struct ph_sensor_device *dev = g_ph_dev;
    rt_sensor_data_t data = buf;
    rt_sensor_float_t voltage, ph;

    if (buf == RT_NULL || len < 1)
        return -RT_ERROR;

    voltage = _read_adc_voltage(dev);
    ph = _voltage_to_ph(dev, voltage);

    data->timestamp = rt_sensor_get_ts();
    data->type = RT_SENSOR_TYPE_NONE; /* Sensor框架暂无PH类型，使用NONE */
    data->data.iaq = ph;              /* 借用iaq字段存储PH值 */

    LOG_D("Volt: %.3fV | PH: %.2f | Temp: %.1f℃", voltage, ph, dev->temperature);
    return 1;
}

static rt_err_t ph_sensor_control(rt_sensor_t sensor, int cmd, void *arg)
{
    /* 使用全局指针访问设备 */
    struct ph_sensor_device *dev = g_ph_dev;
    rt_err_t ret = RT_EOK;

    switch (cmd)
    {
    case RT_SENSOR_CTRL_GET_ID:
        *(rt_uint32_t *)arg = 0x01; /* PH传感器ID */
        break;

    case RT_SENSOR_CTRL_SELF_TEST:
        /* 检查ADC输出是否在合理范围(0-3.3V) */
        if (_read_adc_voltage(dev) <= 3.3f && _read_adc_voltage(dev) >= 0.0f)
            ret = RT_EOK;
        else
            ret = -RT_ERROR;
        break;

    case RT_SENSOR_CTRL_SOFT_RESET:
        /* 恢复出厂默认校准参数 */
        dev->volt_ph4 = VOLT_PH4; /* 25℃时PH4对应3532.5mV */
        dev->volt_ph7 = VOLT_PH7; /* 25℃时PH7对应3000mV */
        dev->temperature = 25.0f;
        dev->temp_comp_enable = RT_TRUE;
        LOG_I("PH sensor calibration reset to factory defaults.");
        break;

    case PH_SENSOR_CTRL_CALIB_PH4:
        dev->volt_ph4 = _read_adc_voltage(dev);
        LOG_I("Calibrated [PH4.00]: Volt=%.3fV", dev->volt_ph4);
        break;

    case PH_SENSOR_CTRL_CALIB_PH7:
        dev->volt_ph7 = _read_adc_voltage(dev);
        LOG_I("Calibrated [PH7.00]: Volt=%.3fV", dev->volt_ph7);
        break;

    case PH_SENSOR_CTRL_SET_TEMP:
        if (arg != RT_NULL)
        {
            dev->temperature = *(rt_sensor_float_t *)arg;
            LOG_D("Temperature set to: %.1f℃", dev->temperature);
        }
        break;
    case PH_CTRL_TEMP_COMP_ENABLE:
        dev->temp_comp_enable = RT_TRUE;
        LOG_I("Temperature compensation enabled");
        break;

    case PH_CTRL_TEMP_COMP_DISABLE:
        dev->temp_comp_enable = RT_FALSE;
        LOG_I("Temperature compensation disabled");
        break;
        
    case PH_SENSOR_CTRL_GET_VOLTAGE:
        if (arg != RT_NULL)
        {
            *(rt_sensor_float_t *)arg = _read_adc_voltage(dev);
            ret = RT_EOK;
        }
        else
        {
            ret = -RT_ERROR;
        }
        break;
    default:
        ret = -RT_ENOSYS;
        break;
    }

    return ret;
}

static struct rt_sensor_ops _ph_sensor_ops = {
    .fetch_data = ph_sensor_fetch_data,
    .control = ph_sensor_control,
};

/* ==================== 初始化与配置层 ==================== */
int ph_sensor_init(void)
{
    struct ph_sensor_device *dev;
    rt_err_t ret;

    /* 1. 分配内存 */
    dev = (struct ph_sensor_device *)rt_calloc(1, sizeof(struct ph_sensor_device));
    if (dev == RT_NULL)
    {
        LOG_E("Memory allocation failed");
        return -RT_ENOMEM;
    }

    /* 保存到全局指针 */
    g_ph_dev = dev;

    /* 2. 查找并使能 ADC */
    dev->adc_dev = (rt_adc_device_t)rt_device_find(PH_SENSOR_ADC_DEV_NAME);
    if (dev->adc_dev == RT_NULL)
    {
        LOG_E("ADC device %s not found!", PH_SENSOR_ADC_DEV_NAME);
        rt_free(dev);
        return -RT_ERROR;
    }

    dev->adc_ch = PH_SENSOR_ADC_CHANNEL;
    ret = rt_adc_enable(dev->adc_dev, dev->adc_ch);
    if (ret != RT_EOK)
    {
        LOG_E("ADC channel %d enable failed!", dev->adc_ch);
        rt_free(dev);
        return ret;
    }

    /* 3. 加载默认校准参数 (25℃标准值) */
    dev->volt_ph4 = VOLT_PH4;         /* PH4.00对应3532.5mV */
    dev->volt_ph7 = VOLT_PH7;         /* PH7.00对应3000mV */
    dev->temperature = 25.0f;        /* 默认25℃ */
    dev->temp_comp_enable = RT_TRUE; /* 默认开启温度补偿 */

    /* 4. 填充 Sensor Info */
    dev->sensor.info.type = RT_SENSOR_TYPE_NONE;
    dev->sensor.info.vendor = RT_SENSOR_VENDOR_UNKNOWN;
    dev->sensor.info.name = "ph0";
    dev->sensor.info.unit = RT_SENSOR_UNIT_NONE;
    dev->sensor.info.intf_type = 0;

    dev->sensor.info.mode = 0;
    RT_SENSOR_MODE_SET_POWER(dev->sensor.info.mode, RT_SENSOR_MODE_POWER_MEDIUM);
    RT_SENSOR_MODE_SET_FETCH(dev->sensor.info.mode, RT_SENSOR_MODE_FETCH_POLLING);

    dev->sensor.info.fifo_max = 0;
    dev->sensor.info.acquire_min = 1000; /* 建议1秒读取一次 */
    dev->sensor.info.accuracy.resolution = 0.01f;
    dev->sensor.info.accuracy.error = 0.1f;
    dev->sensor.info.scale.range_min = 0.0f;
    dev->sensor.info.scale.range_max = 14.0f;

    /* 5. 填充 Sensor Config */
    dev->sensor.config.intf.dev_name = (char *)PH_SENSOR_ADC_DEV_NAME;
    dev->sensor.config.intf.arg = (void *)(rt_uint32_t)dev->adc_ch;
    dev->sensor.config.irq_pin.pin = -1;

    /* 6. 绑定与注册（仅传递通道号，避免污染ADC驱动） */
    dev->sensor.ops = &_ph_sensor_ops;
    dev->sensor.parent.user_data = RT_NULL; /* 不再用于传递设备指针 */

    ret = rt_hw_sensor_register(&dev->sensor, dev->sensor.info.name, RT_DEVICE_FLAG_RDONLY,
                                (void *)(rt_uint32_t)dev->adc_ch);
    if (ret != RT_EOK)
    {
        LOG_E("Sensor register failed, err: %d", ret);
        rt_adc_disable(dev->adc_dev, dev->adc_ch);
        rt_free(dev);
        return ret;
    }

    LOG_I("PH sensor init success! (ADC: %s, Ch: %d)", PH_SENSOR_ADC_DEV_NAME, PH_SENSOR_ADC_CHANNEL);
    return RT_EOK;
}

/* 自动初始化 (仅在 Kconfig 勾选时编译) */
#if defined(BSP_USING_PH_SENSOR)
INIT_DEVICE_EXPORT(ph_sensor_init);
#endif