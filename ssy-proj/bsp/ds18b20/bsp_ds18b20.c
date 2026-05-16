#include "bsp_ds18b20.h"

/* 日志配置 */
#define DBG_TAG "sensor.ds18b20"
#ifdef BSP_USING_DS18B20_DEBUG
#define DBG_LVL DBG_LOG
#else
#define DBG_LVL DBG_ERROR
#endif
#include <rtdbg.h>

/* DS18B20 精度配置 */
#define DS18B20_PRECISION_9BIT  (0x1F)
#define DS18B20_PRECISION_10BIT (0x3F)
#define DS18B20_PRECISION_11BIT (0x5F)
#define DS18B20_PRECISION_12BIT (0x7F)

struct ds18b20_device
{
    struct rt_sensor_device sensor;
    rt_base_t data_pin;
    uint8_t precision;
    rt_uint32_t convert_delay_ms;
};

/* ==================== 单总线底层时序（关中断保护） ==================== */
static rt_err_t onewire_reset(rt_base_t pin)
{
    rt_err_t ret = RT_ERROR;
    rt_base_t level = rt_hw_interrupt_disable();    // 关中断，保护时序

    rt_pin_mode(pin, PIN_MODE_OUTPUT_OD);
    rt_pin_write(pin, PIN_LOW);
    DELAY(600);

    rt_pin_write(pin, PIN_HIGH);
    DELAY(50);

    if (rt_pin_read(pin) == PIN_LOW)
    {
        ret = RT_EOK;
        DELAY(250);
    }

    rt_hw_interrupt_enable(level);                  // 恢复中断
    return ret;
}

static void onewire_write_byte(rt_base_t pin, uint8_t byte)
{
    uint8_t i;
    rt_base_t level = rt_hw_interrupt_disable();

    for (i = 0; i < 8; i++)
    {
        rt_pin_write(pin, PIN_LOW);
        DELAY(2);
        if (byte & 0x01)
        {
            rt_pin_write(pin, PIN_HIGH);
            DELAY(60);
        }
        else
        {
            DELAY(80);
            rt_pin_write(pin, PIN_HIGH);
            DELAY(2);
        }
        byte >>= 1;
    }

    rt_hw_interrupt_enable(level);
}

static uint8_t onewire_read_byte(rt_base_t pin)
{
    uint8_t i, byte = 0;
    rt_base_t level = rt_hw_interrupt_disable();

    for (i = 0; i < 8; i++)
    {
        byte >>= 1;
        rt_pin_write(pin, PIN_LOW);
        DELAY(2);
        rt_pin_write(pin, PIN_HIGH);
        DELAY(10);
        if (rt_pin_read(pin) == PIN_HIGH)
            byte |= 0x80;
        DELAY(50);
    }

    rt_hw_interrupt_enable(level);
    return byte;
}

/* ==================== DS18B20 协议层 ==================== */
static rt_err_t ds18b20_set_precision(struct ds18b20_device *dev, uint8_t precision)
{
    rt_err_t ret;
    rt_sensor_t sensor = &dev->sensor;

    ret = onewire_reset(dev->data_pin);
    if (ret != RT_EOK) return ret;

    onewire_write_byte(dev->data_pin, 0xCC);
    onewire_write_byte(dev->data_pin, 0x4E);
    onewire_write_byte(dev->data_pin, 0x00);
    onewire_write_byte(dev->data_pin, 0x00);
    onewire_write_byte(dev->data_pin, precision);

    dev->precision = precision;
    switch (precision)
    {
    case DS18B20_PRECISION_9BIT:
        dev->convert_delay_ms = 100;
        sensor->info.accuracy.resolution = 0.5f;
        sensor->info.acquire_min = 93.75f;
        break;
    case DS18B20_PRECISION_10BIT:
        dev->convert_delay_ms = 200;
        sensor->info.accuracy.resolution = 0.25f;
        sensor->info.acquire_min = 187.5f;
        break;
    case DS18B20_PRECISION_11BIT:
        dev->convert_delay_ms = 400;
        sensor->info.accuracy.resolution = 0.125f;
        sensor->info.acquire_min = 375.0f;
        break;
    case DS18B20_PRECISION_12BIT:
    default:
        dev->convert_delay_ms = 800;
        dev->precision = DS18B20_PRECISION_12BIT;
        sensor->info.accuracy.resolution = 0.0625f;
        sensor->info.acquire_min = 750.0f;
        break;
    }
    return RT_EOK;
}

static rt_err_t ds18b20_convert_temp(struct ds18b20_device *dev)
{
    rt_err_t ret = onewire_reset(dev->data_pin);
    if (ret != RT_EOK) return ret;

    onewire_write_byte(dev->data_pin, 0xCC);
    onewire_write_byte(dev->data_pin, 0x44);

    /* 转换期间不需要关中断，但需要等待足够长时间 */
    rt_thread_mdelay(dev->convert_delay_ms);
    return RT_EOK;
}

static rt_err_t ds18b20_read_temp_raw(struct ds18b20_device *dev, rt_int16_t *temp_raw)
{
    rt_err_t ret = onewire_reset(dev->data_pin);
    if (ret != RT_EOK) return ret;

    onewire_write_byte(dev->data_pin, 0xCC);
    onewire_write_byte(dev->data_pin, 0xBE);

    uint8_t lsb = onewire_read_byte(dev->data_pin);
    uint8_t msb = onewire_read_byte(dev->data_pin);
    *temp_raw = (msb << 8) | lsb;
    return RT_EOK;
}

/* ==================== Sensor V2 接口 ==================== */
static rt_ssize_t ds18b20_sensor_fetch_data(rt_sensor_t sensor, rt_sensor_data_t buf, rt_size_t len)
{
    struct ds18b20_device *dev = (struct ds18b20_device *)sensor->parent.user_data;
    rt_sensor_data_t data = buf;
    rt_int16_t temp_raw;
    rt_err_t ret;

    if (buf == RT_NULL || len < 1)
        return -RT_ERROR;

    ret = ds18b20_convert_temp(dev);
    if (ret != RT_EOK) return (rt_ssize_t)ret;

    ret = ds18b20_read_temp_raw(dev, &temp_raw);
    if (ret != RT_EOK) return (rt_ssize_t)ret;

    data->type = RT_SENSOR_TYPE_TEMP;
    data->data.temp = (rt_sensor_float_t)temp_raw / 16.0f;
    data->timestamp = rt_sensor_get_ts();
    return 1;
}

static rt_err_t ds18b20_sensor_control(rt_sensor_t sensor, int cmd, void *arg)
{
    struct ds18b20_device *dev = (struct ds18b20_device *)sensor->parent.user_data;
    rt_uint8_t accuracy_mode;
    uint8_t precision;
    rt_err_t ret = RT_EOK;

    switch (cmd)
    {
    case RT_SENSOR_CTRL_SET_ACCURACY_MODE:
        accuracy_mode = *(rt_uint8_t *)arg;
        switch (accuracy_mode)
        {
        case RT_SENSOR_MODE_ACCURACY_HIGHEST: precision = DS18B20_PRECISION_12BIT; break;
        case RT_SENSOR_MODE_ACCURACY_HIGH:    precision = DS18B20_PRECISION_11BIT; break;
        case RT_SENSOR_MODE_ACCURACY_MEDIUM:  precision = DS18B20_PRECISION_10BIT; break;
        default:                              precision = DS18B20_PRECISION_9BIT;  break;
        }
        ret = ds18b20_set_precision(dev, precision);
        if (ret == RT_EOK)
            RT_SENSOR_MODE_SET_ACCURACY(sensor->info.mode, accuracy_mode);
        break;

    case RT_SENSOR_CTRL_SET_FETCH_MODE:
        if (*(rt_uint8_t *)arg == RT_SENSOR_MODE_FETCH_POLLING)
        {
            RT_SENSOR_MODE_SET_FETCH(sensor->info.mode, RT_SENSOR_MODE_FETCH_POLLING);
            ret = RT_EOK;
        }
        else ret = -RT_ENOSYS;
        break;

    case RT_SENSOR_CTRL_SELF_TEST:
        ret = onewire_reset(dev->data_pin);
        break;

    case RT_SENSOR_CTRL_SOFT_RESET:
        ret = ds18b20_set_precision(dev, DS18B20_PRECISION_12BIT);
        if (ret == RT_EOK)
            RT_SENSOR_MODE_SET_ACCURACY(sensor->info.mode, RT_SENSOR_MODE_ACCURACY_HIGHEST);
        break;

    default:
        ret = -RT_ENOSYS;
    }
    return ret;
}

static struct rt_sensor_ops ds18b20_sensor_ops = {
    .fetch_data = ds18b20_sensor_fetch_data,
    .control = ds18b20_sensor_control,
};

/* ==================== 初始化 ==================== */
int ds18b20_init(void)
{
#if !defined(BSP_USING_DS18B20)
    LOG_E("DS18B20 not enabled in Kconfig");
    return -RT_ERROR;
#endif

    /* 开启 DWT（用于微秒延时） */
    ds18b20_dwt_enable();

    struct ds18b20_device *dev = rt_calloc(1, sizeof(struct ds18b20_device));
    if (!dev) return -RT_ENOMEM;

    dev->data_pin = DATA_PIN;
    dev->precision = DS18B20_PRECISION_12BIT;
    dev->convert_delay_ms = 800;

    rt_pin_mode(dev->data_pin, PIN_MODE_OUTPUT_OD);
    rt_pin_write(dev->data_pin, PIN_HIGH);

    if (onewire_reset(dev->data_pin) != RT_EOK)
    {
        LOG_E("Device not found");
        rt_free(dev);
        return -RT_ERROR;
    }

    /* 填充 Sensor V2 信息 */
    dev->sensor.info.type       = RT_SENSOR_TYPE_TEMP;
    dev->sensor.info.vendor     = RT_SENSOR_VENDOR_MAXIM;
    dev->sensor.info.name       = "ds18b20";
    dev->sensor.info.unit       = RT_SENSOR_UNIT_CELSIUS;
    dev->sensor.info.intf_type  = RT_SENSOR_INTF_ONEWIRE;
    dev->sensor.info.mode       = 0;
    RT_SENSOR_MODE_SET_ACCURACY(dev->sensor.info.mode, RT_SENSOR_MODE_ACCURACY_HIGHEST);
    RT_SENSOR_MODE_SET_POWER(dev->sensor.info.mode, RT_SENSOR_MODE_POWER_MEDIUM);
    RT_SENSOR_MODE_SET_FETCH(dev->sensor.info.mode, RT_SENSOR_MODE_FETCH_POLLING);
    dev->sensor.info.fifo_max            = 0;
    dev->sensor.info.acquire_min         = 750.0f;
    dev->sensor.info.accuracy.resolution = 0.0625f;
    dev->sensor.info.accuracy.error      = 0.5f;
    dev->sensor.info.scale.range_min     = -55.0f;
    dev->sensor.info.scale.range_max     = 125.0f;

    dev->sensor.config.intf.dev_name = "onewire";
    dev->sensor.config.intf.type     = RT_SENSOR_INTF_ONEWIRE;
    dev->sensor.config.intf.arg      = (void *)DATA_PIN;
    dev->sensor.config.irq_pin.pin   = -1;

    dev->sensor.ops = &ds18b20_sensor_ops;
    dev->sensor.parent.user_data = dev;

    if (rt_hw_sensor_register(&dev->sensor, "ds18b20", RT_DEVICE_FLAG_RDONLY, dev) != RT_EOK)
    {
        LOG_E("Sensor register failed");
        rt_free(dev);
        return -RT_ERROR;
    }

    LOG_I("DS18B20 initialized successfully");
    return RT_EOK;
}
INIT_DEVICE_EXPORT(ds18b20_init);