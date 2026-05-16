#include "bsp_key.h"

/************************* 私有数据结构 *************************/
// 单个按键配置结构体
struct bsp_key_config
{
    rt_base_t pin;       // GPIO 引脚
    rt_uint8_t code;     // 按键编码
};

// 按键设备结构体
struct bsp_key_device
{
    struct rt_device parent;  // 字符设备基类
    struct rt_thread thread;  // 按键扫描线程
    rt_uint8_t stack[BSP_KEY_THREAD_STACK_SIZE]; // 线程栈
    
    struct rt_ringbuffer *event_rb; // 事件环形缓冲区
    struct rt_semaphore read_sem;   // 读信号量（用于阻塞等待事件）
    
    const struct bsp_key_config *config; // 按键配置表指针
    rt_uint8_t state[BSP_KEY_NUM];       // 按键状态机状态
    rt_uint32_t press_time[BSP_KEY_NUM]; // 按键按下时间戳
    rt_uint32_t release_time[BSP_KEY_NUM]; // 按键释放时间戳
    rt_bool_t long_pressed[BSP_KEY_NUM];  // 长按是否已触发
};

/************************* 按键配置表 *************************/
static const struct bsp_key_config key_config_table[BSP_KEY_NUM] =
{
    {BSP_KEY_OK_PIN, BSP_KEY_OK},
    {BSP_KEY_ESC_PIN, BSP_KEY_ESC},
    {BSP_KEY_UP_PIN, BSP_KEY_UP},
    {BSP_KEY_DOWN_PIN, BSP_KEY_DOWN},
};

/************************* 全局变量 *************************/
static struct bsp_key_device key_dev;
static rt_bool_t initialized = RT_FALSE;

/************************* 内部辅助函数：上报按键事件 *************************/
static void bsp_key_report_event(struct bsp_key_device *key, rt_uint8_t key_code, rt_uint8_t event_type)
{
    struct bsp_key_event event;
    
    event.key = key_code;
    event.event = event_type;
    event.timestamp = rt_tick_get_millisecond();
    
    // 将事件写入环形缓冲区
    if (rt_ringbuffer_put(key->event_rb, (rt_uint8_t *)&event, sizeof(event)) == sizeof(event))
    {
        // 释放读信号量，唤醒等待的应用线程
        rt_sem_release(&key->read_sem);
    }
}

/************************* 设备操作接口 *************************/
static rt_err_t bsp_key_open(struct rt_device *dev, rt_uint16_t oflag)
{
    struct bsp_key_device *key = (struct bsp_key_device *)dev;
    
    // 启动按键扫描线程
    if (rt_thread_startup(&key->thread) != RT_EOK)
    {
        rt_kprintf("bsp_key: failed to start scan thread\n");
        return -RT_ERROR;
    }
    
    rt_kprintf("bsp_key: device opened\n");
    return RT_EOK;
}

static rt_err_t bsp_key_close(struct rt_device *dev)
{
    struct bsp_key_device *key = (struct bsp_key_device *)dev;
    
    // 挂起按键扫描线程
    rt_thread_suspend(&key->thread);
    
    // 清空事件队列
    rt_ringbuffer_reset(key->event_rb);
    rt_sem_control(&key->read_sem, RT_IPC_CMD_RESET, RT_NULL);
    
    // 重置所有按键状态
    rt_memset(key->state, 0, sizeof(key->state));
    rt_memset(key->press_time, 0, sizeof(key->press_time));
    rt_memset(key->release_time, 0, sizeof(key->release_time));
    rt_memset(key->long_pressed, 0, sizeof(key->long_pressed));
    
    rt_kprintf("bsp_key: device closed\n");
    return RT_EOK;
}

static rt_ssize_t bsp_key_read(struct rt_device *dev, rt_off_t pos, void *buffer, rt_size_t size)
{
    struct bsp_key_device *key = (struct bsp_key_device *)dev;
    rt_ssize_t read_size = 0;
    
    // 检查参数
    if (buffer == RT_NULL || size < sizeof(struct bsp_key_event))
    {
        return 0;
    }
    
    // 等待事件（阻塞式）
    if (rt_sem_take(&key->read_sem, RT_WAITING_FOREVER) != RT_EOK)
    {
        return 0;
    }
    
    // 从环形缓冲区读取事件
    read_size = rt_ringbuffer_get(key->event_rb, (rt_uint8_t *)buffer, sizeof(struct bsp_key_event));
    
    return (rt_ssize_t)read_size;
}

static const struct rt_device_ops bsp_key_ops =
{
    RT_NULL,         // init
    bsp_key_open,    // open
    bsp_key_close,   // close
    bsp_key_read,    // read
    RT_NULL,         // write
    RT_NULL,         // control
};

/************************* 按键扫描线程 *************************/
static void bsp_key_scan_thread(void *parameter)
{
    struct bsp_key_device *key = (struct bsp_key_device *)parameter;
    rt_uint32_t current_time;
    rt_base_t pin_level;
    
    rt_kprintf("bsp_key: scan thread started\n");
    
    while (1)
    {
        current_time = rt_tick_get_millisecond();
        
        for (int i = 0; i < BSP_KEY_NUM; i++)
        {
            // 读取当前引脚电平
            pin_level = rt_pin_read(key->config[i].pin);
            
            switch (key->state[i])
            {
                case 0: // 空闲状态，等待按键按下
                    if (pin_level == BSP_KEY_PRESS_LEVEL)
                    {
                        // 检测到按下，进入消抖状态
                        key->press_time[i] = current_time;
                        key->state[i] = 1;
                    }
                    break;
                    
                case 1: // 按下消抖状态
                    if (pin_level == BSP_KEY_PRESS_LEVEL)
                    {
                        if ((current_time - key->press_time[i]) >= BSP_KEY_DEBOUNCE_TIME)
                        {
                            // 消抖完成，确认按下
                            key->state[i] = 2;
                            key->long_pressed[i] = RT_FALSE;
                            
                            // 检查是否是双击
                            if ((current_time - key->release_time[i]) <= BSP_KEY_DOUBLE_CLICK_TIME)
                            {
                                // 双击事件
                                bsp_key_report_event(key, key->config[i].code, BSP_KEY_EVENT_DOUBLE_CLICK);
                                key->release_time[i] = 0; // 重置释放时间，避免三击误判
                            }
                            else
                            {
                                // 单击按下事件
                                bsp_key_report_event(key, key->config[i].code, BSP_KEY_EVENT_PRESSED);
                            }
                        }
                    }
                    else
                    {
                        // 抖动，回到空闲状态
                        key->state[i] = 0;
                    }
                    break;
                    
                case 2: // 按键已按下，等待释放或长按
                    if (pin_level == BSP_KEY_PRESS_LEVEL)
                    {
                        if (!key->long_pressed[i] && 
                            (current_time - key->press_time[i]) >= BSP_KEY_LONG_PRESS_TIME)
                        {
                            // 长按触发
                            key->long_pressed[i] = RT_TRUE;
                            bsp_key_report_event(key, key->config[i].code, BSP_KEY_EVENT_LONG_PRESS);
                            key->press_time[i] = current_time; // 重置时间用于连续按
                        }
                        else if (key->long_pressed[i] && 
                                 (current_time - key->press_time[i]) >= BSP_KEY_CONTINUOUS_INTERVAL)
                        {
                            // 连续按事件
                            bsp_key_report_event(key, key->config[i].code, BSP_KEY_EVENT_CONTINUOUS);
                            key->press_time[i] = current_time;
                        }
                    }
                    else
                    {
                        // 检测到释放，进入释放消抖状态
                        key->release_time[i] = current_time;
                        key->state[i] = 3;
                    }
                    break;
                    
                case 3: // 释放消抖状态
                    if (pin_level != BSP_KEY_PRESS_LEVEL)
                    {
                        if ((current_time - key->release_time[i]) >= BSP_KEY_DEBOUNCE_TIME)
                        {
                            // 消抖完成，确认释放
                            key->state[i] = 0;
                            
                            // 上报释放事件
                            bsp_key_report_event(key, key->config[i].code, BSP_KEY_EVENT_RELEASED);
                        }
                    }
                    else
                    {
                        // 抖动，回到按下状态
                        key->state[i] = 2;
                    }
                    break;
            }
        }
        
        // 休眠 10ms，控制扫描频率
        rt_thread_mdelay(10);
    }
}

/************************* 驱动初始化函数 *************************/
int bsp_key_init(void)
{
    if (initialized)
        return RT_EOK;
    
    rt_kprintf("bsp_key: initializing...\n");
    
    // 1. 初始化所有 GPIO 引脚为浮空输入（外部已有上拉电阻）
    for (int i = 0; i < BSP_KEY_NUM; i++)
    {
        rt_pin_mode(key_config_table[i].pin, PIN_MODE_INPUT);
        rt_kprintf("bsp_key: pin %d initialized as input\n", key_config_table[i].pin);
    }
    
    // 2. 初始化事件环形缓冲区
    key_dev.event_rb = rt_ringbuffer_create(BSP_KEY_EVENT_QUEUE_SIZE * sizeof(struct bsp_key_event));
    if (key_dev.event_rb == RT_NULL)
    {
        rt_kprintf("bsp_key: failed to create event ringbuffer\n");
        return -RT_ENOMEM;
    }
    
    // 3. 初始化读信号量
    rt_sem_init(&key_dev.read_sem, "key_read_sem", 0, RT_IPC_FLAG_FIFO);
    
    // 4. 初始化字符设备
    rt_device_init(&key_dev.parent);
    key_dev.parent.type = RT_Device_Class_Char;
    key_dev.parent.ops = &bsp_key_ops;
    key_dev.parent.user_data = RT_NULL;
    
    // 5. 初始化私有数据
    key_dev.config = key_config_table;
    rt_memset(key_dev.state, 0, sizeof(key_dev.state));
    rt_memset(key_dev.press_time, 0, sizeof(key_dev.press_time));
    rt_memset(key_dev.release_time, 0, sizeof(key_dev.release_time));
    rt_memset(key_dev.long_pressed, 0, sizeof(key_dev.long_pressed));
    
    // 6. 创建按键扫描线程（创建但不启动，open 时启动）
    rt_thread_init(&key_dev.thread,
                   BSP_KEY_THREAD_NAME,
                   bsp_key_scan_thread,
                   &key_dev,
                   key_dev.stack,
                   sizeof(key_dev.stack),
                   BSP_KEY_THREAD_PRIORITY,
                   BSP_KEY_THREAD_TIMESLICE);
    
    // 7. 注册字符设备
    if (rt_device_register(&key_dev.parent, BSP_KEY_DEVICE_NAME, RT_DEVICE_FLAG_RDONLY) != RT_EOK)
    {
        rt_kprintf("bsp_key: failed to register device\n");
        rt_ringbuffer_destroy(key_dev.event_rb);
        return -RT_ERROR;
    }
    
    initialized = RT_TRUE;
    rt_kprintf("bsp_key: initialization complete, device name: %s\n", BSP_KEY_DEVICE_NAME);
    
    return RT_EOK;
}
INIT_DEVICE_EXPORT(bsp_key_init); // 系统启动时自动初始化