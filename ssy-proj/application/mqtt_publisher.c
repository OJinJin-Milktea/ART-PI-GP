/* mqtt_publisher.c */
#include "mqtt_publisher.h"
#include "data_center.h"
#include "bsp_esp8266.h"
#include <string.h>

#define DBG_TAG "mqtt.publisher"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* 配置（与之前相同） */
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

#define PUBLISHER_THREAD_STACK_SIZE 2048
#define PUBLISHER_THREAD_PRIORITY 14
#define PUBLISHER_THREAD_TIMESLICE 10
#define PUBLISH_INTERVAL_NORMAL_MS 5000
#define PUBLISH_INTERVAL_ALARM_MS 2000
#define RECONNECT_INTERVAL_MS 5000

static rt_thread_t publisher_tid = RT_NULL;
static rt_bool_t mqtt_connected = RT_FALSE;
static rt_bool_t esp8266_initialized = RT_FALSE;

static void mqtt_msg_callback(const char *topic, const char *payload, rt_size_t len)
{
    LOG_I("MQTT recv topic: %s, data: %.*s", topic, len, payload);
}

static rt_err_t esp8266_driver_init(void)
{
    if (esp8266_initialized)
        return RT_EOK;
    if (esp8266_init() != ESP8266_OK)
        return -RT_ERROR;
    esp8266_initialized = RT_TRUE;
    return RT_EOK;
}

static rt_err_t mqtt_connect_all(void)
{
    esp8266_err_t ret;
    char ip[32];

    ret = esp8266_rst();
    if (ret)
        return -RT_ERROR;
    ret = esp8266_test();
    if (ret)
        return -RT_ERROR;
    ret = esp8266_set_mode(1);
    if (ret)
        return -RT_ERROR;
    ret = esp8266_connect_wifi(WIFI_SSID, WIFI_PASSWORD);
    if (ret)
    {
        data_center_set_wifi_status(RT_FALSE);
        return ret;
    }
    ret = esp8266_get_ip(ip, sizeof(ip));
    if (ret)
    {
        data_center_set_wifi_status(RT_FALSE);
        return ret;
    }
    data_center_set_wifi_status(RT_TRUE);
    ret = esp8266_mqtt_usercfg(MQTT_LINK_ID, MQTT_USERNAME, MQTT_PASSWORD);
    ret |= esp8266_mqtt_ClientIdcfg(MQTT_LINK_ID, MQTT_CLIENT_ID);
    if (ret)
        return -RT_ERROR;
    ret = esp8266_mqtt_connect(MQTT_LINK_ID, MQTT_HOST, MQTT_PORT, MQTT_KEEPALIVE);
    if (ret)
    {
        data_center_set_mqtt_status(RT_FALSE);
        return ret;
    }
    esp8266_mqtt_subscribe(MQTT_LINK_ID, MQTT_SUB_TOPIC, 1);
    esp8266_set_mqtt_msg_cb(mqtt_msg_callback);
    data_center_set_mqtt_status(RT_TRUE);
    mqtt_connected = RT_TRUE;
    return RT_EOK;
}

static void publisher_thread_entry(void *parameter)
{
    device_data_t dev_data;
    char payload[256];
    rt_uint32_t interval;

    if (esp8266_driver_init() != RT_EOK)
        return;
    while (mqtt_connect_all() != RT_EOK)
    {
        rt_thread_mdelay(RECONNECT_INTERVAL_MS);
    }

    while (1)
    {
        data_center_get_all(&dev_data);
        /* 动态发布间隔 */
        interval = (dev_data.alarm_turb || dev_data.alarm_ph || dev_data.alarm_temp)
                       ? PUBLISH_INTERVAL_ALARM_MS
                       : PUBLISH_INTERVAL_NORMAL_MS;

        // rt_snprintf(payload, sizeof(payload),
        //             "{\\\"params\\\":{\\\"turbidity\\\":%.1f,\\\"ph\\\":%.2f,\\\"temperature\\\":%.1f,"
        //             "\\\"alarm_turb\\\":%d,\\\"alarm_ph\\\":%d,\\\"alarm_temp\\\":%d}}",
        //             dev_data.turbidity, dev_data.ph, dev_data.temperature,
        //             dev_data.alarm_turb, dev_data.alarm_ph, dev_data.alarm_temp);
        rt_snprintf(payload, sizeof(payload),
                    "{\\\"params\\\":{\\\"temperature\\\":%.1f\\,\\\"turbidity\\\":%.0f\\,\\\"ph\\\":%.2f}}",
                    dev_data.temperature,dev_data.turbidity,dev_data.ph);

        if (esp8266_mqtt_publish(MQTT_LINK_ID, MQTT_PUB_TOPIC, payload, 1, 0) == ESP8266_OK)
        {
            LOG_D("发布成功");
            
            data_center_increment_publish_cnt();
            LOG_D("发布第%d条消息: %s\n", g_device_data.publish_cnt, payload);
        }
        else
        {
            LOG_E("发布失败");
            data_center_increment_error_cnt();
            mqtt_connected = RT_FALSE;
            data_center_set_mqtt_status(RT_FALSE);
            while (mqtt_connect_all() != RT_EOK)
                rt_thread_mdelay(RECONNECT_INTERVAL_MS);
        }
        rt_thread_mdelay(interval);
    }
}

int mqtt_publisher_init(void)
{
    publisher_tid = rt_thread_create("mqtt_publish", publisher_thread_entry, RT_NULL,
                                     PUBLISHER_THREAD_STACK_SIZE, PUBLISHER_THREAD_PRIORITY, PUBLISHER_THREAD_TIMESLICE);
    if (publisher_tid)
    {
        rt_thread_startup(publisher_tid);
        return RT_EOK;
    }
    return -RT_ERROR;
}