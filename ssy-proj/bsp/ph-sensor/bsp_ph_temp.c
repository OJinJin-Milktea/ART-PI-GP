#include "bsp_ph_temp.h"

// 必须放在 #include <rtdbg.h> 之前
#define DBG_TAG "sensor.ph_temp"

#ifdef BSP_USING_PH_SENSOR_DEBUG
#define DBG_LVL DBG_LOG
#else
#define DBG_LVL DBG_ERROR
#endif
#include <rtdbg.h>
#include <math.h>  // 依赖数学库，编译时需链接-lm

/* ==================== 全局设备指针（解决多通道冲突） ==================== */
static struct ph_temp_device *g_ph_temp_dev = RT_NULL;

/* ==================== 私有数据结构定义 ==================== */
struct ph_temp_device
{
    struct rt_sensor_device sensor;
    rt_adc_device_t         adc_dev;  
    rt_uint8_t              adc_ch;
    
    /* NTC热敏电阻参数 */
    rt_sensor_float_t       b_value;    /* B值，默认3950K */
    rt_sensor_float_t       r0;         /* 25℃标称阻值，默认10KΩ */
    rt_sensor_float_t       offset;     /* 温度校准偏移量(℃) */
};

/* ==================== 内部辅助函数 ==================== */
static rt_sensor_float_t _read_adc_voltage(struct ph_temp_device *dev)
{
    rt_uint32_t adc_raw = rt_adc_read(dev->adc_dev, dev->adc_ch);
    /* 16位ADC，3.3V参考电压
     * 若使用其他参考电压，请修改此处数值
     */
    return (rt_sensor_float_t)adc_raw * 3.3f / 65535.0f;
}

static rt_sensor_float_t _voltage_to_resistance(rt_sensor_float_t volt)
{
    /* 基于模块电桥电路推导的公式
     * 电路参数：R12=R13=R14=10KΩ，电源电压5V
     * Vout = 5*(R21 - 10000)/(2*(10000 + R21))
     * 推导得：R21 = (20000*Vout + 50000)/(5 - 2*Vout)
     */
    if (volt >= 2.49f)  // 防止分母为0
    {
        LOG_W("Temperature voltage too high: %.3fV", volt);
        return 10000.0f;
    }
    
    return (20000.0f * volt + 50000.0f) / (5.0f - 2.0f * volt);
}

static rt_sensor_float_t _resistance_to_temperature(struct ph_temp_device *dev, rt_sensor_float_t r)
{
    /* NTC B值公式：1/T = 1/T0 + (1/B)*ln(R/R0)
     * T0 = 298.15K (25℃)
     */
    const rt_sensor_float_t t0 = 298.15f;
    rt_sensor_float_t ln_ratio = logf(r / dev->r0);
    rt_sensor_float_t inv_t = 1.0f / t0 + ln_ratio / dev->b_value;
    rt_sensor_float_t temp_k = 1.0f / inv_t;
    rt_sensor_float_t temp_c = temp_k - 273.15f;
    
    /* 应用校准偏移 */
    temp_c += dev->offset;
    
    /* 范围限制：模块工作温度-10~50℃ */
    if (temp_c < -10.0f) temp_c = -10.0f;
    if (temp_c > 50.0f) temp_c = 50.0f;
    
    return temp_c;
}

/* ==================== Sensor 框架适配层 ==================== */
static rt_ssize_t ph_temp_fetch_data(rt_sensor_t sensor, rt_sensor_data_t buf, rt_size_t len)
{
    /* 使用全局指针访问设备 */
    struct ph_temp_device *dev = g_ph_temp_dev;
    rt_sensor_data_t data = buf;
    rt_sensor_float_t volt, res, temp;

    if (buf == RT_NULL || len < 1) return -RT_ERROR;

    volt = _read_adc_voltage(dev);
    res = _voltage_to_resistance(volt);
    temp = _resistance_to_temperature(dev, res);

    data->timestamp = rt_sensor_get_ts();
    data->type = RT_SENSOR_TYPE_TEMP;
    data->data.temp = temp;

    LOG_D("Volt: %.3fV | R: %.1fΩ | Temp: %.1f℃", volt, res, temp);
    return 1;
}

static rt_err_t ph_temp_control(rt_sensor_t sensor, int cmd, void *arg)
{
    /* 使用全局指针访问设备 */
    struct ph_temp_device *dev = g_ph_temp_dev;
    rt_err_t ret = RT_EOK;

    switch (cmd)
    {
    case RT_SENSOR_CTRL_GET_ID:
        *(rt_uint32_t *)arg = 0x02;
        break;
        
    case RT_SENSOR_CTRL_SELF_TEST:
        {
            rt_sensor_float_t volt = _read_adc_voltage(dev);
            ret = (volt >= 0.0f && volt <= 2.5f) ? RT_EOK : -RT_ERROR;
        }
        break;

    case RT_SENSOR_CTRL_SOFT_RESET:
        dev->b_value = 3950.0f;
        dev->r0 = 10000.0f;
        dev->offset = 0.0f;
        LOG_I("Temperature sensor reset to defaults.");
        break;

    case PH_TEMP_CTRL_SET_B_VALUE:
        if (arg != RT_NULL)
        {
            dev->b_value = *(rt_sensor_float_t *)arg;
            LOG_I("NTC B-value set to: %.0fK", dev->b_value);
        }
        break;
        
    case PH_TEMP_CTRL_CALIB_SINGLE:
        if (arg != RT_NULL)
        {
            rt_sensor_float_t actual = *(rt_sensor_float_t *)arg;
            rt_sensor_float_t measured = _resistance_to_temperature(dev, _voltage_to_resistance(_read_adc_voltage(dev)));
            dev->offset = actual - measured;
            LOG_I("Calibrated: Measured=%.1f℃, Actual=%.1f℃, Offset=%.1f℃", measured, actual, dev->offset);
        }
        break;

    default:
        ret = -RT_ENOSYS;
        break;
    }
    return ret;
}

static struct rt_sensor_ops _ph_temp_ops = {
    .fetch_data = ph_temp_fetch_data,
    .control    = ph_temp_control,
};

/* ==================== 初始化与注册 ==================== */
int ph_temp_init(void)
{
    struct ph_temp_device *dev;
    rt_err_t ret;

    /* 1. 分配设备内存 */
    dev = (struct ph_temp_device *)rt_calloc(1, sizeof(struct ph_temp_device));
    if (dev == RT_NULL)
    {
        LOG_E("Memory allocation failed");
        return -RT_ENOMEM;
    }

    /* 保存到全局指针 */
    g_ph_temp_dev = dev;

    /* 2. 初始化ADC设备 */
    dev->adc_dev = (rt_adc_device_t)rt_device_find(PH_TEMP_ADC_DEV_NAME);
    if (dev->adc_dev == RT_NULL)
    {
        LOG_E("ADC device %s not found!", PH_TEMP_ADC_DEV_NAME);
        rt_free(dev);
        return -RT_ERROR;
    }
    
    dev->adc_ch = PH_TEMP_ADC_CHANNEL;
    ret = rt_adc_enable(dev->adc_dev, dev->adc_ch);
    if (ret != RT_EOK)
    {
        LOG_E("ADC channel %d enable failed!", dev->adc_ch);
        rt_free(dev);
        return ret;
    }

    /* 3. 加载默认参数 */
    dev->b_value = 3950.0f;  /* 工业标准10K NTC B值 */
    dev->r0 = 10000.0f;      /* 25℃标称阻值 */
    dev->offset = 0.0f;

    /* 4. 填充传感器信息 */
    dev->sensor.info.type = RT_SENSOR_TYPE_TEMP;
    dev->sensor.info.vendor = RT_SENSOR_VENDOR_UNKNOWN;
    dev->sensor.info.name = "pht0";
    dev->sensor.info.unit = RT_SENSOR_UNIT_CELSIUS;
    dev->sensor.info.intf_type = 0;
    
    dev->sensor.info.mode = 0;
    RT_SENSOR_MODE_SET_POWER(dev->sensor.info.mode, RT_SENSOR_MODE_POWER_MEDIUM);
    RT_SENSOR_MODE_SET_FETCH(dev->sensor.info.mode, RT_SENSOR_MODE_FETCH_POLLING);

    dev->sensor.info.fifo_max = 0;
    dev->sensor.info.acquire_min = 1000;  /* 温度采样间隔1秒 */
    dev->sensor.info.accuracy.resolution = 0.1f;
    dev->sensor.info.accuracy.error = 0.5f;
    dev->sensor.info.scale.range_min = -10.0f;
    dev->sensor.info.scale.range_max = 50.0f;

    /* 5. 配置接口信息 */
    dev->sensor.config.intf.dev_name = (char *)PH_TEMP_ADC_DEV_NAME;
    dev->sensor.config.intf.arg = (void*)(rt_uint32_t)dev->adc_ch;
    dev->sensor.config.irq_pin.pin = -1;

    /* 6. 注册传感器设备（仅传递通道号） */
    dev->sensor.ops = &_ph_temp_ops;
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

    LOG_I("PH temperature sensor init success! (ADC: %s, Ch: %d)", PH_TEMP_ADC_DEV_NAME, PH_TEMP_ADC_CHANNEL);
    return RT_EOK;
}

/* 自动初始化 */
#if defined(BSP_USING_PH_TEMP)
INIT_DEVICE_EXPORT(ph_temp_init);
#endif