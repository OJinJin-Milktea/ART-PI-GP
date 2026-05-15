#include "bsp_esp8266.h"
#include <rtthread.h>
#include <string.h>
#include <stdlib.h> /* 包含rand()函数头文件 */

/* 线程通用配置（删除重复定义，使用头文件中的定义） */
#define ESP8266_TEST_THREAD_STACK_SIZE (2048)
#define ESP8266_TEST_THREAD_PRIORITY (RT_THREAD_PRIORITY_MAX - 2)
#define ESP8266_TEST_THREAD_TIMESLICE (10)
#define ESP8266_TEST_THREAD_NAME "esp8266_task"

/* ====================== 请修改以下配置参数 ====================== */
#define WIFI_SSID "FAST-BEE5"
#define WIFI_PASSWORD "wdsj1234."

#define MQTT_LINK_ID 0
#define MQTT_CLIENT_ID "k1lyiDFWKuu.ARTPI|securemode=2\\,signmethod=hmacsha256\\,timestamp=1778588408673|"
#define MQTT_USERNAME "ARTPI&k1lyiDFWKuu"
#define MQTT_PASSWORD "0f6618d1562b57069e39346570406123e817d3df61968ae1c9f97eb7849be275"
#define MQTT_HOST "iot-06z00hlg2jy9zdu.mqtt.iothub.aliyuncs.com"
#define MQTT_PORT 1883
#define MQTT_KEEPALIVE 1
#define MQTT_SUB_TOPIC "/sys/k1lyiDFWKuu/ARTPI/thing/event/property/post_reply"
#define MQTT_PUB_TOPIC "/sys/k1lyiDFWKuu/ARTPI/thing/event/property/post"
/* ================================================================ */

/* ANSI颜色定义（串口终端彩色输出） */
#define COLOR_RED "\033[31m"
#define COLOR_GREEN "\033[32m"
#define COLOR_YELLOW "\033[33m"
#define COLOR_RESET "\033[0m"

/* 线程句柄静态定义，仅本文件可见，符合封装性要求 */
static rt_thread_t esp8266_tid = RT_NULL;
static rt_bool_t esp8266_online = RT_FALSE; /* ESP8266在线状态标志 */

/**
 * @brief  MQTT消息接收回调函数
 * @param  topic: 收到消息的主题
 * @param  payload: 消息内容
 * @param  payload_len: 消息长度
 * @retval 无
 */
static void mqtt_msg_callback(const char *topic, const char *payload, rt_size_t payload_len)
{
    rt_kprintf("\n" COLOR_YELLOW "【收到MQTT消息】" COLOR_RESET "\n");
    rt_kprintf("主题: %s\n", topic);
    rt_kprintf("内容: %.*s\n", (int)payload_len, payload);
    rt_kprintf("----------------------------------------\n");
}

/**
 * @brief  ESP8266全功能分步测试函数
 * @retval RT_EOK: 全部测试通过; -RT_ERROR: 某一步测试失败
 */
static rt_err_t esp8266_test_all(void)
{
    esp8266_err_t ret;
    char ip_buf[32] = {0};

    rt_kprintf("\n" COLOR_GREEN "========== ESP8266 全功能测试开始 ==========" COLOR_RESET "\n");

    /* 1. 初始化ESP8266驱动 */
    rt_kprintf("[1/9] 初始化ESP8266驱动... ");
    ret = esp8266_init();
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败 (错误码: %d)" COLOR_RESET "\n", ret);
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");

    /* 2. 复位ESP8266模块，确保状态绝对干净 */
    rt_kprintf("[2/9] 复位ESP8266模块... ");
    ret = esp8266_rst();
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");

    /* 3. AT指令连通性测试 */
    rt_kprintf("[3/9] AT指令测试... ");
    ret = esp8266_test();
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
        rt_kprintf("请检查: 1.硬件连接 2.ESP8266供电 3.固件是否正常\n");
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");

    /* 4. 设置为STA模式 */
    rt_kprintf("[4/9] 设置STA模式... ");
    ret = esp8266_set_mode(1);
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");

    /* 5. 连接WiFi（仅当自动连接失败时执行） */
    rt_kprintf("[5/9] 检查WiFi连接状态... ");
    if (esp8266_dev.info.wifi_got_ip)
    {
        rt_kprintf(COLOR_GREEN "已自动连接" COLOR_RESET "\n");
    }
    else
    {
        rt_kprintf("手动连接WiFi: %s... ", WIFI_SSID);
        ret = esp8266_connect_wifi(WIFI_SSID, WIFI_PASSWORD);
        if (ret != ESP8266_OK)
        {
            rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
            rt_kprintf("请检查: 1.WiFi名称密码 2.信号强度\n");
            return -RT_ERROR;
        }
        rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");
    }

    /* 6. 获取IP地址 */
    rt_kprintf("[6/9] 获取IP地址... ");
    ret = esp8266_get_ip(ip_buf, sizeof(ip_buf));
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET " IP: %s\n", ip_buf);

    /* 7. 配置MQTT参数 */
    rt_kprintf("[7/9] 配置MQTT参数... ");
    ret = esp8266_mqtt_usercfg(MQTT_LINK_ID, MQTT_USERNAME, MQTT_PASSWORD);
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");

    /* 8. 配置MQTT客户端ID */
    rt_kprintf("[8/9] 配置MQTT客户端ID... ");
    ret = esp8266_mqtt_ClientIdcfg(MQTT_LINK_ID, MQTT_CLIENT_ID);
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
        rt_kprintf("请检查: 2.MQTT的ClientId\n");
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");

    // int16_t delays = 5;
    // rt_kprintf(COLOR_GREEN "延迟 %d s" COLOR_RESET "\n", delays);
    // rt_thread_mdelay(delays * 1000);
    // rt_kprintf(COLOR_GREEN "延迟结束" COLOR_RESET "\n");

    /* 7. 连接MQTT服务器 */
    rt_kprintf("[9/9] 连接阿里云MQTT服务器... ");
    ret = esp8266_mqtt_connect(MQTT_LINK_ID, MQTT_HOST, MQTT_PORT, MQTT_KEEPALIVE);
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
        rt_kprintf("请检查: 1.网络连接 2.MQTT参数 3.设备是否在阿里云平台激活\n");
        return -RT_ERROR;
    }
    rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");

    /* 订阅主题 */
    rt_kprintf("订阅主题: %s... ", MQTT_SUB_TOPIC);
    ret = esp8266_mqtt_subscribe(MQTT_LINK_ID, MQTT_SUB_TOPIC, 1);
    if (ret != ESP8266_OK)
    {
        rt_kprintf(COLOR_RED "失败" COLOR_RESET "\n");
    }
    else
    {
        rt_kprintf(COLOR_GREEN "成功" COLOR_RESET "\n");
    }

    /* 设置MQTT消息回调 */
    esp8266_set_mqtt_msg_cb(mqtt_msg_callback);

    esp8266_online = RT_TRUE;
    rt_kprintf(COLOR_GREEN "========== ESP8266 全部测试通过 ==========" COLOR_RESET "\n\n");

    return RT_EOK;
}

/**
 * @brief  ESP8266线程入口函数
 * @param  parameter: 线程入口参数，无业务参数时传RT_NULL
 * @retval 无
 */
static void esp8266_thread_entry(void *parameter)
{
    rt_err_t ret;
    rt_uint32_t publish_count = 0;
    float temperature = 25.0f;
    float tds = 50.0f;
    float ph = 7.0f;
    char payload[256] = {0};

    /* 先执行全功能测试 */
    ret = esp8266_test_all();
    if (ret != RT_EOK)
    {
        rt_kprintf(COLOR_RED "ESP8266测试失败，线程退出" COLOR_RESET "\n");
        return;
    }

    /* 线程主循环，常驻执行 */
    while (1)
    {
        if (esp8266_online)
        {
            /* 模拟传感器数据（实际项目中替换为真实传感器读数） */
            temperature += (float)(rand() % 10 - 5) / 10.0f; /* 温度在±0.5范围内波动 */
            tds += (float)(rand() % 20 - 10) / 10.0f;        /* TDS在±1范围内波动 */
            ph += (float)(rand() % 10 - 5) / 100.0f;         /* pH在±0.05范围内波动 */

            /* 构造阿里云物模型格式的JSON数据 */
            rt_snprintf(payload, sizeof(payload),
                        "{\\\"params\\\":{\\\"temperature\\\":%.1f\\,\\\"tds\\\":%.0f\\,\\\"ph\\\":%.2f}}",
                        temperature, tds, ph);

            /* 发布消息 */
            rt_kprintf("发布第%d条消息: %s\n", ++publish_count, payload);
            ret = esp8266_mqtt_publish(MQTT_LINK_ID, MQTT_PUB_TOPIC, payload, 1, 0);

            if (ret != ESP8266_OK)
            {
                rt_kprintf(COLOR_RED "发布失败 (错误码: %d)" COLOR_RESET "\n", ret);
                /* 发布失败时可以尝试重连 */
                // esp8266_online = RT_FALSE;
                // esp8266_test_all();
            }
            else
            {
                rt_kprintf(COLOR_GREEN "发布成功" COLOR_RESET "\n");
            }
        }

        /* 每5秒发布一次数据 */
        rt_thread_mdelay(5000);
    }
}

/**
 * @brief  ESP8266线程初始化函数
 * @note   遵循RT-Thread自动初始化规范，通过INIT_APP_EXPORT自动执行
 * @retval RT_EOK: 初始化成功; -RT_ERROR: 线程创建失败
 */
int esp8266_thread_init(void)
{
    esp8266_tid = rt_thread_create(
        ESP8266_TEST_THREAD_NAME,
        esp8266_thread_entry,
        RT_NULL,
        ESP8266_TEST_THREAD_STACK_SIZE,
        ESP8266_TEST_THREAD_PRIORITY,
        ESP8266_TEST_THREAD_TIMESLICE);

    /* 线程创建结果校验 */
    if (esp8266_tid != RT_NULL)
    {
        rt_thread_startup(esp8266_tid);
        rt_kprintf("[ESP8266] 测试线程创建成功!\n");
        return RT_EOK;
    }
    else
    {
        rt_kprintf(COLOR_RED "[ESP8266] 测试线程创建失败!" COLOR_RESET "\n");
        return -RT_ERROR;
    }
}

/* 导出到应用层自动初始化，执行顺序：组件初始化 → 本函数 → main线程 */
//INIT_APP_EXPORT(esp8266_thread_init);