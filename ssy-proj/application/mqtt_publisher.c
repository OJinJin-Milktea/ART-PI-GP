#include "mqtt_publisher.h"
#include "data_center.h"
#include "sensor_collector.h"
#include "bsp_esp8266.h"
#include <string.h>

#define DBG_TAG "mqtt.publisher"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* ====================== 配置参数（与你原有测试代码一致） ====================== */
#define WIFI_SSID "FAST-BEE5"
#define WIFI_PASSWORD "wdsj1234."

#define MQTT_LINK_ID 0
#define MQTT_CLIENT_ID "k1lyiDFWKuu.ARTPI|securemode=2\\,signmethod=hmacsha256\\,timestamp=1778588408673|"
#define MQTT_USERNAME "ARTPI&k1lyiDFWKuu"
#define MQTT_PASSWORD "0f6618d1562b57069e39346570406123e817d3df61968ae1c9f97eb7849be275"
#define MQTT_HOST "iot-06z00hlg2jy9zdu.mqtt.iothub.aliyuncs.com"
#define MQTT_PORT 1883
#define MQTT_KEEPALIVE 1 
#define MQTT_PUB_TOPIC "/sys/k1lyiDFWKuu/ARTPI/thing/event/property/post"
#define MQTT_SUB_TOPIC "/sys/k1lyiDFWKuu/ARTPI/thing/event/property/post_reply"

/* 线程配置 */
#define PUBLISHER_THREAD_STACK_SIZE 2048
#define PUBLISHER_THREAD_PRIORITY 14
#define PUBLISHER_THREAD_TIMESLICE 10
#define PUBLISH_INTERVAL_MS 5000   /* 5秒发布一次 */
#define RECONNECT_INTERVAL_MS 5000 /* 重连间隔5秒 */

static rt_thread_t publisher_tid = RT_NULL;
static rt_bool_t mqtt_connected = RT_FALSE;
static rt_bool_t esp8266_initialized = RT_FALSE; // 新增：标记ESP8266驱动是否已初始化

/**
 * @brief  MQTT消息接收回调
 */
static void mqtt_msg_callback(const char *topic, const char *payload, rt_size_t payload_len)
{
    LOG_I("Received MQTT message on topic: %s", topic);
    LOG_I("Payload: %.*s", (int)payload_len, payload);
    /* 这里可以添加下行命令处理逻辑，更新到数据中心 */
}
/**
 * @brief  仅初始化一次ESP8266驱动（重连时不再调用）
 */
static rt_err_t esp8266_driver_init(void)
{
    if (esp8266_initialized)
    {
        return RT_EOK;
    }

    esp8266_err_t ret = esp8266_init();
    if (ret != ESP8266_OK)
    {
        LOG_E("ESP8266 init failed, err: %d", ret);
        return -RT_ERROR;
    }

    esp8266_initialized = RT_TRUE;
    LOG_I("ESP8266 driver initialized once");
    return RT_EOK;
}

/**
 * @brief  初始化ESP8266并连接WiFi和MQTT
 * @retval RT_EOK: 成功; 其他: 失败
 */
static rt_err_t mqtt_connect_all(void)
{
    
    esp8266_err_t ret;
    char ip_buf[32] = {0};

    LOG_I("Starting ESP8266 initialization...");

    /* 2. 复位模块 */
    ret = esp8266_rst();
    if (ret != ESP8266_OK)
    {
        LOG_E("ESP8266 reset failed");
        return -RT_ERROR;
    }

    /* 3. AT测试 */
    ret = esp8266_test();
    if (ret != ESP8266_OK)
    {
        LOG_E("AT test failed");
        return -RT_ERROR;
    }

    /* 4. 设置STA模式 */
    ret = esp8266_set_mode(1);
    if (ret != ESP8266_OK)
    {
        LOG_E("Set STA mode failed");
        return -RT_ERROR;
    }

    /* 5. 连接WiFi */
    LOG_I("Connecting to WiFi: %s...", WIFI_SSID);
    ret = esp8266_connect_wifi(WIFI_SSID, WIFI_PASSWORD);
    if (ret != ESP8266_OK)
    {
        LOG_E("WiFi connect failed");
        data_center_set_wifi_status(RT_FALSE);
        return -RT_ERROR;
    }

    /* 6. 获取IP */
    ret = esp8266_get_ip(ip_buf, sizeof(ip_buf));
    if (ret != ESP8266_OK)
    {
        LOG_E("Get IP failed");
        data_center_set_wifi_status(RT_FALSE);
        return -RT_ERROR;
    }
    LOG_I("WiFi connected, IP: %s", ip_buf);
    data_center_set_wifi_status(RT_TRUE);

    /* 7. 配置MQTT参数 */
    ret = esp8266_mqtt_usercfg(MQTT_LINK_ID, MQTT_USERNAME, MQTT_PASSWORD);
    if (ret != ESP8266_OK)
    {
        LOG_E("MQTT user config failed");
        return -RT_ERROR;
    }

    ret = esp8266_mqtt_ClientIdcfg(MQTT_LINK_ID, MQTT_CLIENT_ID);
    if (ret != ESP8266_OK)
    {
        LOG_E("MQTT client ID config failed");
        return -RT_ERROR;
    }

    /* 8. 连接MQTT服务器 */
    LOG_I("Connecting to MQTT server: %s:%d...", MQTT_HOST, MQTT_PORT);
    ret = esp8266_mqtt_connect(MQTT_LINK_ID, MQTT_HOST, MQTT_PORT, MQTT_KEEPALIVE);
    if (ret != ESP8266_OK)
    {
        LOG_E("MQTT connect failed");
        data_center_set_mqtt_status(RT_FALSE);
        return -RT_ERROR;
    }

    /* 9. 订阅主题 */
    ret = esp8266_mqtt_subscribe(MQTT_LINK_ID, MQTT_SUB_TOPIC, 1);
    if (ret != ESP8266_OK)
    {
        LOG_W("MQTT subscribe failed, but continue publishing");
    }

    /* 10. 设置消息回调 */
    esp8266_set_mqtt_msg_cb(mqtt_msg_callback);

    LOG_I("MQTT connected successfully");
    data_center_set_mqtt_status(RT_TRUE);
    mqtt_connected = RT_TRUE;
    
    return RT_EOK;

}

/**
 * @brief  MQTT发布线程入口
 */
static void publisher_thread_entry(void *parameter)
{
    sensor_collector_init();
    device_data_t device_data;
    char payload[256] = {0};
    esp8266_err_t ret;

    if (esp8266_driver_init() != RT_EOK)
    {
        LOG_E("ESP8266 driver init failed, thread exit");
        return;
    }

    /* 首次连接 */
    while (mqtt_connect_all() != RT_EOK)
    {
        LOG_E("Initial connection failed, retrying in %dms...", RECONNECT_INTERVAL_MS);
        data_center_increment_error_cnt();
        rt_thread_mdelay(RECONNECT_INTERVAL_MS);
    }

    LOG_I("MQTT publisher started, publishing every %dms", PUBLISH_INTERVAL_MS);

    while (1)
    {
        if (mqtt_connected)
        {
            /* 从数据中心获取所有数据 */
            data_center_get_all(&device_data);

            /* 构造阿里云物模型JSON（只包含已有的浊度数据） */
            rt_snprintf(payload, sizeof(payload),
                        "{\\\"params\\\":{\\\"turbidity\\\":%.1f}}",
                        device_data.turbidity);

            /* 发布消息 */
            LOG_D("Publishing: %s", payload);
            ret = esp8266_mqtt_publish(MQTT_LINK_ID, MQTT_PUB_TOPIC, payload, 1, 0);

            if (ret == ESP8266_OK)
            {
                LOG_I("Publish success, count: %d", device_data.publish_cnt + 1);
                data_center_increment_publish_cnt();
            }
            else
            {
                LOG_E("Publish failed, err: %d", ret);
                data_center_increment_error_cnt();
                mqtt_connected = RT_FALSE;
                data_center_set_mqtt_status(RT_FALSE);
            }
        }
        else
        {
            /* 重连逻辑 */
            LOG_I("Reconnecting to MQTT...");
            if (mqtt_connect_all() != RT_EOK)
            {
                LOG_E("Reconnect failed, retrying in %dms...", RECONNECT_INTERVAL_MS);
                data_center_increment_error_cnt();
            }
        }

        /* 休眠到下一个发布周期 */
        rt_thread_mdelay(PUBLISH_INTERVAL_MS);
    }
}

/**
 * @brief  初始化MQTT发布线程
 */
int mqtt_publisher_init(void)
{
    publisher_tid = rt_thread_create(
        "mqtt_publish",
        publisher_thread_entry,
        RT_NULL,
        PUBLISHER_THREAD_STACK_SIZE,
        PUBLISHER_THREAD_PRIORITY,
        PUBLISHER_THREAD_TIMESLICE);

    if (publisher_tid != RT_NULL)
    {
        rt_thread_startup(publisher_tid);
        LOG_I("MQTT publisher thread created successfully");
        return RT_EOK;
    }
    else
    {
        LOG_E("Failed to create MQTT publisher thread");
        return -RT_ERROR;
    }
}

/* 自动初始化 */
INIT_APP_EXPORT(mqtt_publisher_init);