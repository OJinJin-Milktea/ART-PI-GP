#include "bsp_ds18b20.h"

// 必须放在 #include <rtdbg.h> 之前
#define DBG_TAG "sensor.ds18b20"

#ifdef BSP_USING_DS18B20_DEBUG
#define DBG_LVL DBG_LOG // 启用调试：输出所有级别日志
#else
#define DBG_LVL DBG_ERROR // 未启用调试：仅输出错误日志
#endif
#include <rtdbg.h>

/* ==================== 私有数据结构定义 ==================== */
/* DS18B20 精度配置（对应暂存器第4、5位，低3位固定为1） */
#define DS18B20_PRECISION_9BIT (0x1F)  /* 9位，转换时间93.75ms */
#define DS18B20_PRECISION_10BIT (0x3F) /* 10位，转换时间187.5ms */
#define DS18B20_PRECISION_11BIT (0x5F) /* 11位，转换时间375ms */
#define DS18B20_PRECISION_12BIT (0x7F) /* 12位，转换时间750ms（默认） */

/* DS18B20 私有设备结构体 */
struct ds18b20_device
{
    struct rt_sensor_device sensor; /* 标准 Sensor V2 设备 */
    rt_base_t data_pin;             /* 单总线数据引脚（RTT 编号） */
    uint8_t precision;              /* 当前精度配置 */
    rt_uint32_t convert_delay_ms;   /* 对应精度的转换延时 */
};

/* ==================== 单总线底层时序层（静态函数） ==================== */
/*
 * 函数名：onewire_reset
 * 描述：单总线复位并检测 DS18B20 存在
 * 返回：RT_EOK-存在，RT_ERROR-不存在
 */
static rt_err_t onewire_reset(rt_base_t pin)
{
    rt_err_t ret = RT_ERROR;

    /* 1. 主机拉低 480-960us（取中间值 600us） */
    rt_pin_mode(pin, PIN_MODE_OUTPUT_OD); /* 开漏输出，双向通信 */
    rt_pin_write(pin, PIN_LOW);
    DELAY(600);

    /* 2. 释放总线，等待 15-60us（取中间值 30us）让 DS18B20 拉低 */
    rt_pin_write(pin, PIN_HIGH);
    DELAY(30);

    /* 3. 读取引脚状态，检测存在脉冲（60-240us） */
    if (rt_pin_read(pin) == PIN_LOW)
    {
        ret = RT_EOK;
        LOG_D("DS18B20 presence pulse detected successfully");
        /* 等待存在脉冲结束（最多 240us，取 250us 余量） */
        DELAY(250);
    }
    else
    {
        LOG_E("DS18B20 presence pulse detection failed");
    }

    return ret;
}

/*
 * 函数名：onewire_write_byte
 * 描述：单总线写1个字节（低位在前）
 */
static void onewire_write_byte(rt_base_t pin, uint8_t byte)
{
    uint8_t i;

    for (i = 0; i < 8; i++)
    {
        /* 拉低总线启动写时序 */
        rt_pin_write(pin, PIN_LOW);
        DELAY(2); /* 1-15us 内释放（写1）或保持（写0） */

        if (byte & 0x01)
        {
            /* 写1：释放总线，保持高电平 ≥60us */
            rt_pin_write(pin, PIN_HIGH);
            DELAY(60);
        }
        else
        {
            /* 写0：保持低电平 60-120us（取 80us） */
            DELAY(80);
            rt_pin_write(pin, PIN_HIGH);
            DELAY(2); /* 写周期之间留 2us 余量 */
        }

        byte >>= 1; /* 右移，处理下一位 */
    }
}

/*
 * 函数名：onewire_read_byte
 * 描述：单总线读1个字节（低位在前）
 * 返回：读取到的字节
 */
static uint8_t onewire_read_byte(rt_base_t pin)
{
    uint8_t i, byte = 0;

    for (i = 0; i < 8; i++)
    {
        byte >>= 1; /* 右移，先读低位 */

        /* 拉低总线启动读时序（1-15us） */
        rt_pin_write(pin, PIN_LOW);
        DELAY(2);

        /* 释放总线，在 15-60us 内读取（取 10us 后读） */
        rt_pin_write(pin, PIN_HIGH);
        DELAY(10);

        if (rt_pin_read(pin) == PIN_HIGH)
        {
            byte |= 0x80; /* 读到1，置最高位（后续右移到对应位置） */
        }

        DELAY(50); /* 读周期之间留余量，凑够 ≥60us */
    }

    return byte;
}

/* ==================== DS18B20 协议层（静态函数） ==================== */
/*
 * 函数名：ds18b20_set_precision
 * 描述：设置 DS18B20 精度（不保存到 EEPROM），并更新 Sensor Info
 * 返回：RT_EOK-成功，RT_ERROR-失败
 */
static rt_err_t ds18b20_set_precision(struct ds18b20_device *dev, uint8_t precision)
{
    rt_err_t ret;
    rt_sensor_t sensor = &dev->sensor;

    /* 1. 复位并检测存在 */
    ret = onewire_reset(dev->data_pin);
    if (ret != RT_EOK)
    {
        return ret;
    }

    /* 2. 跳过 ROM + 写暂存器命令 */
    onewire_write_byte(dev->data_pin, 0xCC);
    onewire_write_byte(dev->data_pin, 0x4E);

    /* 3. 写暂存器（高/低报警阈值可以随便写，这里写0） */
    onewire_write_byte(dev->data_pin, 0x00);      /* 高报警阈值 TH */
    onewire_write_byte(dev->data_pin, 0x00);      /* 低报警阈值 TL */
    onewire_write_byte(dev->data_pin, precision); /* 配置寄存器 */

    /* 4. 更新私有数据和 Sensor Info */
    dev->precision = precision;
    switch (precision)
    {
    case DS18B20_PRECISION_9BIT:
        dev->convert_delay_ms = 100; /* 留余量 */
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

    LOG_D("DS18B20 precision set successfully: %d bits, res: %.4fC", 
          (dev->precision >> 5) + 9, sensor->info.accuracy.resolution);
    return RT_EOK;
}

/*
 * 函数名：ds18b20_convert_temp
 * 描述：启动 DS18B20 温度转换
 * 返回：RT_EOK-成功，RT_ERROR-失败
 */
static rt_err_t ds18b20_convert_temp(struct ds18b20_device *dev)
{
    rt_err_t ret;

    /* 1. 复位并检测存在 */
    ret = onewire_reset(dev->data_pin);
    if (ret != RT_EOK)
    {
        return ret;
    }

    /* 2. 跳过 ROM + 温度转换命令 */
    onewire_write_byte(dev->data_pin, 0xCC);
    onewire_write_byte(dev->data_pin, 0x44);

    /* 3. 等待转换完成（用延时，简单可靠） */
    rt_thread_mdelay(dev->convert_delay_ms);

    LOG_D("DS18B20 temperature conversion completed");
    return RT_EOK;
}

/*
 * 函数名：ds18b20_read_temp_raw
 * 描述：读取 DS18B20 原始温度值（16位有符号数）
 * 返回：RT_EOK-成功，RT_ERROR-失败
 */
static rt_err_t ds18b20_read_temp_raw(struct ds18b20_device *dev, rt_int16_t *temp_raw)
{
    rt_err_t ret;
    uint8_t temp_lsb, temp_msb;

    /* 1. 复位并检测存在 */
    ret = onewire_reset(dev->data_pin);
    if (ret != RT_EOK)
    {
        return ret;
    }

    /* 2. 跳过 ROM + 读暂存器命令 */
    onewire_write_byte(dev->data_pin, 0xCC);
    onewire_write_byte(dev->data_pin, 0xBE);

    /* 3. 读取前2字节（温度低字节在前，高字节在后） */
    temp_lsb = onewire_read_byte(dev->data_pin);
    temp_msb = onewire_read_byte(dev->data_pin);

    /* 4. 组合成16位有符号数 */
    *temp_raw = (temp_msb << 8) | temp_lsb;

    LOG_D("DS18B20 raw temperature read successfully: 0x%04X", *temp_raw);
    return RT_EOK;
}

/* ==================== Sensor 框架适配层 ==================== */
/*
 * 函数名：ds18b20_sensor_fetch_data
 * 描述：Sensor V2 框架标准接口 - 获取温度数据
 * 返回：成功读取的数据个数（通常为1），失败返回负值错误码
 */
static rt_ssize_t ds18b20_sensor_fetch_data(rt_sensor_t sensor, rt_sensor_data_t buf, rt_size_t len)
{
    struct ds18b20_device *dev = (struct ds18b20_device *)sensor->parent.user_data;
    rt_sensor_data_t data = buf;
    rt_int16_t temp_raw;
    rt_err_t ret;

    /* 1. 参数检查 */
    if (buf == RT_NULL || len < 1)
    {
        return -RT_ERROR;
    }

    /* 2. 启动温度转换 */
    ret = ds18b20_convert_temp(dev);
    if (ret != RT_EOK)
    {
        return (rt_ssize_t)ret;
    }

    /* 3. 读取原始温度值 */
    ret = ds18b20_read_temp_raw(dev, &temp_raw);
    if (ret != RT_EOK)
    {
        return (rt_ssize_t)ret;
    }

    /* 4. 转换为 Sensor V2 框架标准格式（浮点数摄氏度） */
    data->type = RT_SENSOR_TYPE_TEMP;
    data->data.temp = (rt_sensor_float_t)temp_raw / 16.0f; /* 12位精度：1LSB = 0.0625°C */
    data->timestamp = rt_sensor_get_ts();

    LOG_D("DS18B20 temperature data obtained: %.3fC", data->data.temp);
    return 1; /* 返回成功读取的样本数量 */
}

/*
 * 函数名：ds18b20_sensor_control
 * 描述：Sensor V2 框架标准接口 - 控制设备
 * 返回：RT_EOK-成功，其他-失败
 */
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
        
        /* 将 Sensor V2 通用精度等级映射为 DS18B20 具体精度 */
        switch (accuracy_mode)
        {
        case RT_SENSOR_MODE_ACCURACY_HIGHEST:
            precision = DS18B20_PRECISION_12BIT;
            break;
        case RT_SENSOR_MODE_ACCURACY_HIGH:
            precision = DS18B20_PRECISION_11BIT;
            break;
        case RT_SENSOR_MODE_ACCURACY_MEDIUM:
            precision = DS18B20_PRECISION_10BIT;
            break;
        case RT_SENSOR_MODE_ACCURACY_LOW:
        case RT_SENSOR_MODE_ACCURACY_LOWEST:
            precision = DS18B20_PRECISION_9BIT;
            break;
        default:
            precision = DS18B20_PRECISION_12BIT;
            break;
        }

        ret = ds18b20_set_precision(dev, precision);
        if (ret == RT_EOK)
        {
            /* 更新 Info 中的 Mode 字段 */
            RT_SENSOR_MODE_SET_ACCURACY(sensor->info.mode, accuracy_mode);
        }
        break;

    case RT_SENSOR_CTRL_SET_FETCH_MODE:
        /* DS18B20 仅支持轮询模式 */
        if (*(rt_uint8_t *)arg == RT_SENSOR_MODE_FETCH_POLLING)
        {
            RT_SENSOR_MODE_SET_FETCH(sensor->info.mode, RT_SENSOR_MODE_FETCH_POLLING);
            ret = RT_EOK;
        }
        else
        {
            LOG_W("DS18B20 only supports polling mode.");
            ret = -RT_ENOSYS;
        }
        break;

    case RT_SENSOR_CTRL_SELF_TEST:
        /* 自检：检测设备是否存在 */
        ret = onewire_reset(dev->data_pin);
        break;

    case RT_SENSOR_CTRL_SOFT_RESET:
        /* 软复位：恢复默认 12位 精度 */
        ret = ds18b20_set_precision(dev, DS18B20_PRECISION_12BIT);
        if (ret == RT_EOK)
        {
            RT_SENSOR_MODE_SET_ACCURACY(sensor->info.mode, RT_SENSOR_MODE_ACCURACY_HIGHEST);
        }
        break;
        
    case RT_SENSOR_CTRL_GET_ID:
        /* DS18B20 无专用 ID 寄存器，返回 0 */
        *(rt_uint32_t *)arg = 0; 
        break;

    default:
        LOG_W("DS18B20 unsupported control command: 0x%02X", cmd);
        ret = -RT_ENOSYS;
    }

    return ret;
}

/* Sensor 框架操作函数表 */
static struct rt_sensor_ops ds18b20_sensor_ops = {
    .fetch_data = ds18b20_sensor_fetch_data,
    .control = ds18b20_sensor_control,
};

/* ==================== 初始化与配置层 ==================== */
/*
 * 函数名：ds18b20_init
 * 描述：DS18B20 初始化函数
 * 返回：RT_EOK-成功，其他-失败
 */
int ds18b20_init(void)
{
    struct ds18b20_device *dev = RT_NULL;
    rt_err_t ret;

    /* 1. 检查 Kconfig 配置是否启用 */
#if !defined(BSP_USING_DS18B20)
    LOG_E("DS18B20 is not enabled in Kconfig");
    return -RT_ERROR;
#endif

    /* 2. 分配私有设备内存 */
    dev = (struct ds18b20_device *)rt_calloc(1, sizeof(struct ds18b20_device));
    if (dev == RT_NULL)
    {
        LOG_E("DS18B20 private device memory allocation failed");
        return -RT_ENOMEM;
    }

    /* 3. 初始化私有数据 */
    dev->data_pin = DATA_PIN;
    dev->precision = DS18B20_PRECISION_12BIT;
    dev->convert_delay_ms = 800;

    /* 4. 初始化 GPIO（开漏输出，初始高电平） */
    rt_pin_mode(dev->data_pin, PIN_MODE_OUTPUT_OD);
    rt_pin_write(dev->data_pin, PIN_HIGH);
    LOG_D("DS18B20 data pin initialized: RTT pin=%d", dev->data_pin);

    /* 5. 复位并检测 DS18B20 存在 */
    ret = onewire_reset(dev->data_pin);
    if (ret != RT_EOK)
    {
        LOG_E("DS18B20 device not found, check wiring/pin");
        rt_free(dev);
        return ret;
    }

    /* 6. 初始化 Sensor V2 设备信息 (Info) */
    dev->sensor.info.type = RT_SENSOR_TYPE_TEMP;
    dev->sensor.info.vendor = RT_SENSOR_VENDOR_MAXIM;
    dev->sensor.info.name = "ds18b20";
    dev->sensor.info.unit = RT_SENSOR_UNIT_CELSIUS;
    dev->sensor.info.intf_type = RT_SENSOR_INTF_ONEWIRE;
    
    /* 初始化工作模式：最高精度、轮询获取 */
    dev->sensor.info.mode = 0;
    RT_SENSOR_MODE_SET_ACCURACY(dev->sensor.info.mode, RT_SENSOR_MODE_ACCURACY_HIGHEST);
    RT_SENSOR_MODE_SET_POWER(dev->sensor.info.mode, RT_SENSOR_MODE_POWER_MEDIUM); /* DS18B20 无特殊功耗模式，设为中等 */
    RT_SENSOR_MODE_SET_FETCH(dev->sensor.info.mode, RT_SENSOR_MODE_FETCH_POLLING);

    dev->sensor.info.fifo_max = 0;
    dev->sensor.info.acquire_min = 750.0f; /* 12位转换时间 */
    dev->sensor.info.accuracy.resolution = 0.0625f;
    dev->sensor.info.accuracy.error = 0.5f;    /* 典型误差 */
    dev->sensor.info.scale.range_min = -55.0f;  /*  datasheet 范围 */
    dev->sensor.info.scale.range_max = 125.0f;

    /* 7. 初始化 Sensor V2 配置 (Config) */
    dev->sensor.config.intf.dev_name = "onewire"; /* 接口名称 */
    dev->sensor.config.intf.type = RT_SENSOR_INTF_ONEWIRE;
    dev->sensor.config.intf.arg = (void *)DATA_PIN; /* 引脚号作为参数 */
    dev->sensor.config.irq_pin.pin = -1; /* 不使用中断 */

    /* 8. 绑定 Sensor 设备操作函数和私有数据 */
    dev->sensor.ops = &ds18b20_sensor_ops;
    dev->sensor.parent.user_data = dev;

    /* 9. 注册为标准 Sensor V2 设备 */
    ret = rt_hw_sensor_register(&dev->sensor, dev->sensor.info.name, RT_DEVICE_FLAG_RDONLY, dev);
    if (ret != RT_EOK)
    {
        LOG_E("DS18B20 sensor register failed, err: %d", ret);
        rt_free(dev);
        return ret;
    }

    LOG_I("DS18B20 initialized successfully, device: %s", dev->sensor.info.name);
    return RT_EOK;
}

/* 自动初始化（可选，也可以手动调用 ds18b20_init()） */
INIT_DEVICE_EXPORT(ds18b20_init);