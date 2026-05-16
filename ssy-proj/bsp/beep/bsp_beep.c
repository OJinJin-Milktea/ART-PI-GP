#include "bsp_beep.h"

/************************* 私有数据结构 *************************/
struct bsp_beep_device
{
    struct rt_device parent;
    rt_bool_t is_on;                  // 当前是否发声
    struct rt_timer beep_timer;       // 自动关闭定时器
};

/************************* 全局变量 *************************/
static struct bsp_beep_device beep_dev;
static rt_bool_t initialized = RT_FALSE;

/************************* 自动关闭定时器回调 *************************/
static void beep_timeout(void *parameter)
{
    struct bsp_beep_device *dev = (struct bsp_beep_device *)parameter;
    rt_pin_write(BSP_BEEP_PIN, PIN_LOW);
    dev->is_on = RT_FALSE;
}

/************************* 设备操作接口 *************************/
static rt_err_t bsp_beep_open(rt_device_t dev, rt_uint16_t oflag)
{
    struct bsp_beep_device *beep = (struct bsp_beep_device *)dev;
    
    // 初始化 GPIO 为推挽输出，初始低电平（关闭）
    rt_pin_mode(BSP_BEEP_PIN, PIN_MODE_OUTPUT);
    rt_pin_write(BSP_BEEP_PIN, PIN_LOW);
    beep->is_on = RT_FALSE;
    
    // 初始化自动关闭定时器（单次模式）
    rt_timer_init(&beep->beep_timer,
                  "beep_timer",
                  beep_timeout,
                  beep,
                  0,
                  RT_TIMER_FLAG_ONE_SHOT);
    
    return RT_EOK;
}

static rt_err_t bsp_beep_close(rt_device_t dev)
{
    struct bsp_beep_device *beep = (struct bsp_beep_device *)dev;
    
    // 停止定时器
    rt_timer_stop(&beep->beep_timer);
    // 关闭蜂鸣器
    rt_pin_write(BSP_BEEP_PIN, PIN_LOW);
    beep->is_on = RT_FALSE;
    
    return RT_EOK;
}

static rt_err_t bsp_beep_control(rt_device_t dev, int cmd, void *args)
{
    struct bsp_beep_device *beep = (struct bsp_beep_device *)dev;
    
    switch (cmd)
    {
    case BUZZER_CTL_ON:
        // 如果正在定时关闭，先取消
        rt_timer_stop(&beep->beep_timer);
        rt_pin_write(BSP_BEEP_PIN, PIN_HIGH);
        beep->is_on = RT_TRUE;
        break;
        
    case BUZZER_CTL_OFF:
        rt_timer_stop(&beep->beep_timer);
        rt_pin_write(BSP_BEEP_PIN, PIN_LOW);
        beep->is_on = RT_FALSE;
        break;
        
    case BUZZER_CTL_TOGGLE:
        rt_timer_stop(&beep->beep_timer);
        if (beep->is_on)
        {
            rt_pin_write(BSP_BEEP_PIN, PIN_LOW);
            beep->is_on = RT_FALSE;
        }
        else
        {
            rt_pin_write(BSP_BEEP_PIN, PIN_HIGH);
            beep->is_on = RT_TRUE;
        }
        break;
        
    case BUZZER_CTL_BEEP:
        if (args == RT_NULL)
            return -RT_EINVAL;
        rt_uint32_t ms = *(rt_uint32_t *)args;
        if (ms == 0)
        {
            // 等同于关闭
            rt_timer_stop(&beep->beep_timer);
            rt_pin_write(BSP_BEEP_PIN, PIN_LOW);
            beep->is_on = RT_FALSE;
        }
        else
        {
            // 打开蜂鸣器并启动单次定时器
            rt_timer_stop(&beep->beep_timer);
            rt_pin_write(BSP_BEEP_PIN, PIN_HIGH);
            beep->is_on = RT_TRUE;
            rt_timer_control(&beep->beep_timer, RT_TIMER_CTRL_SET_TIME, &ms);
            rt_timer_start(&beep->beep_timer);
        }
        break;
        
    default:
        return -RT_EINVAL;
    }
    return RT_EOK;
}

static const struct rt_device_ops bsp_beep_ops =
{
    RT_NULL,              // init
    bsp_beep_open,        // open
    bsp_beep_close,       // close
    RT_NULL,              // read
    RT_NULL,              // write
    bsp_beep_control,     // control
};

/************************* 驱动初始化 *************************/
int bsp_beep_init(void)
{
    if (initialized)
        return RT_EOK;
    
    rt_kprintf("bsp_beep: initializing...\n");
    
    // 初始化设备结构
    rt_device_init(&beep_dev.parent);
    beep_dev.parent.type = RT_Device_Class_Miscellaneous;
    beep_dev.parent.ops = &bsp_beep_ops;
    beep_dev.parent.user_data = RT_NULL;
    beep_dev.is_on = RT_FALSE;
    
    // 注册设备
    if (rt_device_register(&beep_dev.parent, BSP_BEEP_DEVICE_NAME, RT_DEVICE_FLAG_RDWR) != RT_EOK)
    {
        rt_kprintf("bsp_beep: failed to register device\n");
        return -RT_ERROR;
    }
    
    initialized = RT_TRUE;
    
    rt_pin_mode(BSP_BEEP_PIN, PIN_MODE_OUTPUT);
    rt_pin_write(BSP_BEEP_PIN, PIN_LOW);

    rt_kprintf("bsp_beep: initialization complete, device name: %s\n", BSP_BEEP_DEVICE_NAME);
    return RT_EOK;
}
INIT_DEVICE_EXPORT(bsp_beep_init);