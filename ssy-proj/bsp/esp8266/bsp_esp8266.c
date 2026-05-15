#include "bsp_esp8266.h"
#include <rtdbg.h>
#include <string.h>

/* 调试配置 */
#define DBG_TAG "bsp.esp8266"

#ifdef BSP_USING_ESP8266_DEBUG
#define DBG_LVL DBG_LOG
#else
#define DBG_LVL DBG_ERROR
#endif

#include <rtdbg.h>

/* ANSI颜色定义 */
#define COLOR_RED "\033[31m"
#define COLOR_GREEN "\033[32m"
#define COLOR_YELLOW "\033[33m"
#define COLOR_BLUE "\033[34m"
#define COLOR_RESET "\033[0m"

/* 带颜色的调试宏 */
#define LOG_E_COLOR(fmt, ...) LOG_E(COLOR_RED fmt COLOR_RESET, ##__VA_ARGS__)
#define LOG_I_COLOR(fmt, ...) LOG_I(COLOR_GREEN fmt COLOR_RESET, ##__VA_ARGS__)
#define LOG_D_ECHO(fmt, ...) LOG_D(COLOR_YELLOW fmt COLOR_RESET, ##__VA_ARGS__)
#define LOG_D_EXTRA(fmt, ...) LOG_D(COLOR_BLUE fmt COLOR_RESET, ##__VA_ARGS__)

/* 全局设备实例 */
esp8266_dev_t esp8266_dev;
static rt_thread_t esp8266_thread;
static struct rt_semaphore rx_data_sem; /* 数据到达信号量 */

/* 串口接收中断回调（每个字节收到都会触发，中断上下文） */
static rt_err_t esp8266_rx_indicate(rt_device_t dev, rt_size_t size)
{
    /* 仅释放信号量唤醒线程，不做任何数据处理 */
    rt_sem_release(&rx_data_sem);
    return RT_EOK;
}

/* 解析一行完整数据 */
static void esp8266_parse_line(char *line)
{
    if (line[0] == '\0')
        return;

    if (esp8266_dev.is_waiting)
    {
        if (strcmp(line, "OK") == 0)
        {
            strncpy(esp8266_dev.status_buf, "OK", sizeof(esp8266_dev.status_buf) - 1);
            LOG_I_COLOR("OK");
            rt_sem_release(&esp8266_dev.rx_sem);
        }
        else if (strcmp(line, "ERROR") == 0)
        {
            strncpy(esp8266_dev.status_buf, "ERROR", sizeof(esp8266_dev.status_buf) - 1);
            LOG_E_COLOR("ERROR");
            rt_sem_release(&esp8266_dev.rx_sem);
        }
        else if (line[0] == '+')
        {
            /* 附加内容（+MQTTCONNECTED等） */
            if (esp8266_dev.extra_len < ESP8266_EXTRA_BUF_SIZE - 1)
            {
                rt_size_t len = strlen(line);
                strncpy(esp8266_dev.extra_buf + esp8266_dev.extra_len, line,
                        ESP8266_EXTRA_BUF_SIZE - esp8266_dev.extra_len - 1);
                esp8266_dev.extra_len += len;
                esp8266_dev.extra_buf[esp8266_dev.extra_len] = '\0';
            }
            LOG_D_EXTRA("Extra: %s", line);
        }
        else
        {
            /* 指令回显 */
            strncpy(esp8266_dev.echo_buf, line, sizeof(esp8266_dev.echo_buf) - 1);
            LOG_D_ECHO("Echo: %s", line);
        }
    }
    else
    {
        /* 异步事件处理（OK之后收到的内容，如+MQTTSUBRECV、模块开机信息） */
        if (strstr(line, "+MQTTSUBRECV:") == line)
        {
            LOG_D_EXTRA("MQTT message received: %s", line);

            /* 解析MQTT消息 */
            char *p = line + strlen("+MQTTSUBRECV:");
            rt_uint8_t link_id;
            char topic[256];
            rt_size_t payload_len;
            char payload[512];

            if (sscanf(p, "%hhu,\"%[^\"]\",%zu,%[^\r\n]",
                       &link_id, topic, &payload_len, payload) == 4)
            {
                if (esp8266_dev.mqtt_msg_cb != NULL)
                {
                    esp8266_dev.mqtt_msg_cb(topic, payload, payload_len);
                }
            }
        }
        /* 解析ESP8266开机信息 */
        else if (strstr(line, "sdk_version:") == line)
        {
            strncpy(esp8266_dev.info.sdk_version, line + strlen("sdk_version:"), sizeof(esp8266_dev.info.sdk_version) - 1);
            LOG_I_COLOR("SDK版本: %s", esp8266_dev.info.sdk_version);
        }
        else if (strstr(line, "firmware_version:") == line)
        {
            strncpy(esp8266_dev.info.firmware_version, line + strlen("firmware_version:"), sizeof(esp8266_dev.info.firmware_version) - 1);
            LOG_I_COLOR("固件版本: %s", esp8266_dev.info.firmware_version);
        }
        else if (strstr(line, "wifi_mac:") == line)
        {
            strncpy(esp8266_dev.info.wifi_mac, line + strlen("wifi_mac:"), sizeof(esp8266_dev.info.wifi_mac) - 1);
            LOG_I_COLOR("WiFi MAC: %s", esp8266_dev.info.wifi_mac);
        }
        else if (strstr(line, "compile_time:") == line && strstr(line, "Ai-Thinker") == NULL)
        {
            /* 跳过第一个compile_time（Ai-Thinker厂商信息），保存第二个固件编译时间 */
            strncpy(esp8266_dev.info.compile_time, line + strlen("compile_time:"), sizeof(esp8266_dev.info.compile_time) - 1);
            LOG_I_COLOR("编译时间: %s", esp8266_dev.info.compile_time);
        }
        else if (strcmp(line, "ready") == 0)
        {
            esp8266_dev.info.is_ready = RT_TRUE;
            LOG_I_COLOR("ESP8266模块准备就绪");
        }
        /* 新增：WiFi状态事件检测 */
        else if (strcmp(line, "WIFI CONNECTED") == 0)
        {
            esp8266_dev.info.wifi_connected = RT_TRUE;
            LOG_I_COLOR("WiFi已连接");
        }
        else if (strcmp(line, "WIFI GOT IP") == 0)
        {
            esp8266_dev.info.wifi_got_ip = RT_TRUE;
            LOG_I_COLOR("已获取IP地址");
        }
        else if (strcmp(line, "WIFI DISCONNECT") == 0)
        {
            esp8266_dev.info.wifi_connected = RT_FALSE;
            esp8266_dev.info.wifi_got_ip = RT_FALSE;
            LOG_I_COLOR("WiFi已断开");
        }
        else if (line[0] == '+')
        {
            LOG_D_EXTRA("Async event: %s", line);
        }
        else
        {
            /* 乱码、bootloader输出等无关信息直接忽略 */
            LOG_D("Ignored: %s", line);
        }
    }
}

/* ESP8266接收处理线程（仅在有数据时被唤醒，无数据时完全休眠） */
static void esp8266_thread_entry(void *parameter)
{
    char read_buf[128];
    char line_buf[ESP8266_LINE_BUF_SIZE];
    rt_size_t line_pos = 0;
    rt_size_t i, read_len;
    char ch;

    while (1)
    {
        /* 永久等待数据信号量，无数据时CPU完全释放 */
        rt_sem_take(&rx_data_sem, RT_WAITING_FOREVER);

        /* 一次性读完驱动缓冲区中所有可用数据 */
        while ((read_len = rt_device_read(esp8266_dev.serial, 0, read_buf, sizeof(read_buf))) > 0)
        {
            for (i = 0; i < read_len; i++)
            {
                ch = read_buf[i];

                if (ch == '\n')
                {
                    /* 检测到换行符，完成一行数据 */
                    line_buf[line_pos] = '\0';

                    /* 去掉末尾的\r（ESP8266返回\r\n换行） */
                    if (line_pos > 0 && line_buf[line_pos - 1] == '\r')
                    {
                        line_buf[line_pos - 1] = '\0';
                    }

                    /* 解析完整行 */
                    esp8266_parse_line(line_buf);
                    line_pos = 0;
                }
                else if (ch != '\r')
                {
                    /* 普通字符，加入行缓冲区 */
                    if (line_pos < ESP8266_LINE_BUF_SIZE - 1)
                    {
                        line_buf[line_pos++] = ch;
                    }
                    else
                    {
                        /* 行超长，重置缓冲区防止溢出 */
                        line_pos = 0;
                        LOG_W("Line too long (>%d bytes), reset buffer", ESP8266_LINE_BUF_SIZE);
                    }
                }
            }
        }
    }
}

/* 发送AT指令并同步等待返回 */
esp8266_err_t esp8266_send_at_cmd(const char *cmd, rt_uint32_t timeout, char **extra)
{
    esp8266_err_t ret = ESP8266_OK;

    if (cmd == NULL)
    {
        return ESP8266_PARAM_ERROR;
    }

    /* 获取发送信号量，保证指令绝对串行执行 */
    if (rt_sem_take(&esp8266_dev.tx_sem, rt_tick_from_millisecond(1000)) != RT_EOK)
    {
        LOG_E_COLOR("Failed to take tx semaphore (busy)");
        return ESP8266_TIMEOUT;
    }

    /* 清空所有缓冲区 */
    memset(esp8266_dev.echo_buf, 0, sizeof(esp8266_dev.echo_buf));
    memset(esp8266_dev.status_buf, 0, sizeof(esp8266_dev.status_buf));
    memset(esp8266_dev.extra_buf, 0, sizeof(esp8266_dev.extra_buf));
    esp8266_dev.extra_len = 0;

    /* 发送指令+换行符 */
    rt_device_write(esp8266_dev.serial, 0, cmd, strlen(cmd));
    rt_device_write(esp8266_dev.serial, 0, "\r\n", 2);

    LOG_D("Send: %s", cmd);

    /* 设置等待标志 */
    esp8266_dev.is_waiting = RT_TRUE;
    esp8266_dev.current_timeout = timeout;

    /* 同步等待返回结果 */
    if (rt_sem_take(&esp8266_dev.rx_sem, rt_tick_from_millisecond(timeout)) != RT_EOK)
    {
        LOG_E_COLOR("Timeout waiting for response (timeout: %dms)", timeout);
        ret = ESP8266_TIMEOUT;
    }
    else
    {
        ret = (strcmp(esp8266_dev.status_buf, "OK") == 0) ? ESP8266_OK : ESP8266_ERROR;
    }

    /* 清除等待标志 */
    esp8266_dev.is_waiting = RT_FALSE;

    /* 返回附加内容（如果有） */
    if (extra != NULL && esp8266_dev.extra_len > 0)
    {
        *extra = esp8266_dev.extra_buf;
    }

    /* 释放发送信号量，允许下一条指令 */
    rt_sem_release(&esp8266_dev.tx_sem);

    return ret;
}

/* 初始化ESP8266驱动（中断模式） */
esp8266_err_t esp8266_init(void)
{
    rt_err_t ret;

    /* 1. 查找串口设备 */
    esp8266_dev.serial = rt_device_find(ESP8266_SERIAL_NAME);
    if (esp8266_dev.serial == NULL)
    {
        LOG_E_COLOR("Serial device %s not found", ESP8266_SERIAL_NAME);
        return ESP8266_DEVICE_NOT_FOUND;
    }

    /* 2. 以标准中断模式打开串口（核心修改：移除所有DMA标志） */
    ret = rt_device_open(esp8266_dev.serial,
                         RT_DEVICE_FLAG_INT_RX | RT_DEVICE_FLAG_INT_TX);
    if (ret != RT_EOK)
    {
        LOG_E_COLOR("Failed to open serial device (ret: %d)", ret);
        return ESP8266_ERROR;
    }

    /* 3. 配置串口参数（115200 8N1） */
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    config.baud_rate = BAUD_RATE_115200;
    config.data_bits = DATA_BITS_8;
    config.stop_bits = STOP_BITS_1;
    config.parity = PARITY_NONE;
    rt_device_control(esp8266_dev.serial, RT_DEVICE_CTRL_CONFIG, &config);

    /* 4. 注册接收中断回调 */
    rt_device_set_rx_indicate(esp8266_dev.serial, esp8266_rx_indicate);

    /* 5. 初始化信号量 */
    rt_sem_init(&esp8266_dev.tx_sem, "esp8266_tx", 1, RT_IPC_FLAG_FIFO);
    rt_sem_init(&esp8266_dev.rx_sem, "esp8266_rx", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&rx_data_sem, "esp8266_data", 0, RT_IPC_FLAG_FIFO);

    /* 6. 初始化设备成员 */
    esp8266_dev.is_waiting = RT_FALSE;
    esp8266_dev.mqtt_msg_cb = NULL;
    memset(&esp8266_dev.info, 0, sizeof(esp8266_dev.info)); // 新增
    esp8266_dev.info.is_ready = RT_FALSE;                   // 新增

    /* 7. 创建并启动接收线程 */
    esp8266_thread = rt_thread_create("esp8266", esp8266_thread_entry, NULL,
                                      ESP8266_THREAD_STACK_SIZE,
                                      ESP8266_THREAD_PRIORITY, 20);
    if (esp8266_thread == NULL)
    {
        LOG_E_COLOR("Failed to create receive thread");
        rt_device_close(esp8266_dev.serial);
        return ESP8266_ERROR;
    }

    rt_thread_startup(esp8266_thread);

    LOG_I("ESP8266 driver initialized successfully (interrupt mode)");

    return ESP8266_OK;
}

/* 基础AT功能实现（完全不变） */
esp8266_err_t esp8266_test(void)
{
    return esp8266_send_at_cmd("AT", 1000, NULL);
}

esp8266_err_t esp8266_rst(void)
{
    esp8266_err_t ret;
    rt_uint32_t start_tick;

    /* 1. 发送复位指令，等待OK响应（复位确认）
     * 注意：AT+RST的OK是在模块复位前返回的，超时1秒足够 */
    ret = esp8266_send_at_cmd("AT+RST", 1000, NULL);
    if (ret != ESP8266_OK)
    {
        LOG_E_COLOR("发送复位指令失败");
        return ret;
    }

    /* 2. 重置所有状态标志 */
    memset(&esp8266_dev.info, 0, sizeof(esp8266_dev.info));
    esp8266_dev.info.is_ready = RT_FALSE;
    esp8266_dev.info.wifi_connected = RT_FALSE;
    esp8266_dev.info.wifi_got_ip = RT_FALSE;

    /* 3. 等待模块启动完成（最多5秒，实测安信可2.2.0固件约2.5秒） */
    LOG_I("等待ESP8266模块启动...");
    start_tick = rt_tick_get();
    while (!esp8266_dev.info.is_ready)
    {
        if (rt_tick_get() - start_tick > rt_tick_from_millisecond(5000))
        {
            LOG_E_COLOR("等待模块就绪超时");
            return ESP8266_TIMEOUT;
        }
        rt_thread_mdelay(10);
    }

    /* 4. 等待自动WiFi连接完成（最多5秒，实测保存WiFi后约0.5秒） */
    LOG_I("等待自动WiFi连接完成...");
    start_tick = rt_tick_get();
    while (!esp8266_dev.info.wifi_got_ip)
    {
        if (rt_tick_get() - start_tick > rt_tick_from_millisecond(5000))
        {
            LOG_D_ECHO("未检测到自动WiFi连接（可能未保存WiFi信息）");
            break;
        }
        rt_thread_mdelay(10);
    }

    /* 5. 彻底清空所有缓冲区，清除所有残留数据 */
    memset(esp8266_dev.echo_buf, 0, sizeof(esp8266_dev.echo_buf));
    memset(esp8266_dev.status_buf, 0, sizeof(esp8266_dev.status_buf));
    memset(esp8266_dev.extra_buf, 0, sizeof(esp8266_dev.extra_buf));
    esp8266_dev.extra_len = 0;

    /* 6. 短延迟确保串口缓冲区完全清空 */
    rt_thread_mdelay(100);

    LOG_I_COLOR("ESP8266复位流程完成，总耗时: %dms", rt_tick_get() - start_tick);
    return ESP8266_OK;
}

esp8266_err_t esp8266_set_mode(rt_uint8_t mode)
{
    char cmd[32];
    rt_snprintf(cmd, sizeof(cmd), "AT+CWMODE=%d", mode);
    return esp8266_send_at_cmd(cmd, 2000, NULL);
}

esp8266_err_t esp8266_connect_wifi(const char *ssid, const char *password)
{
    char cmd[256];
    rt_snprintf(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"", ssid, password);
    return esp8266_send_at_cmd(cmd, 30000, NULL);
}

esp8266_err_t esp8266_disconnect_wifi(void)
{
    return esp8266_send_at_cmd("AT+CWQAP", 5000, NULL);
}

esp8266_err_t esp8266_get_ip(char *ip_buf, rt_size_t buf_len)
{
    char *extra;
    esp8266_err_t ret;

    ret = esp8266_send_at_cmd("AT+CIFSR", 2000, &extra);
    if (ret != ESP8266_OK)
    {
        return ret;
    }

    if (extra == NULL)
    {
        return ESP8266_ERROR;
    }

    char *p = strstr(extra, "STAIP,\"");
    if (p == NULL)
    {
        return ESP8266_ERROR;
    }

    p += strlen("STAIP,\"");
    char *end = strchr(p, '"');
    if (end == NULL)
    {
        return ESP8266_ERROR;
    }

    rt_size_t len = end - p;
    if (len >= buf_len)
    {
        return ESP8266_PARAM_ERROR;
    }

    strncpy(ip_buf, p, len);
    ip_buf[len] = '\0';

    return ESP8266_OK;
}

/* MQTT功能实现（完全不变） */
esp8266_err_t esp8266_mqtt_usercfg(rt_uint8_t link_id,
                                   const char *username, const char *password)
{
    char cmd[512];
    rt_snprintf(cmd, sizeof(cmd),
                "AT+MQTTUSERCFG=%d,1,\"NULL\",\"%s\",\"%s\",0,0,\"\"",
                link_id, username, password);
    return esp8266_send_at_cmd(cmd, 5000, NULL);
}

esp8266_err_t esp8266_mqtt_ClientIdcfg(rt_uint8_t link_id, const char *client_id)
{
    char cmd[512];
    rt_snprintf(cmd, sizeof(cmd),
                "AT+MQTTCLIENTID=%d,\"%s\"",
                link_id, client_id);
    return esp8266_send_at_cmd(cmd, 5000, NULL);
}

esp8266_err_t esp8266_mqtt_connect(rt_uint8_t link_id, const char *host,
                                   rt_uint16_t port, rt_uint8_t keepalive)
{
    char cmd[256];
    rt_snprintf(cmd, sizeof(cmd),
                "AT+MQTTCONN=%d,\"%s\",%d,%d",
                link_id, host, port, keepalive);
    return esp8266_send_at_cmd(cmd, 30000, NULL);
}

esp8266_err_t esp8266_mqtt_disconnect(rt_uint8_t link_id)
{
    char cmd[32];
    rt_snprintf(cmd, sizeof(cmd), "AT+MQTTDISCONN=%d", link_id);
    return esp8266_send_at_cmd(cmd, 5000, NULL);
}

esp8266_err_t esp8266_mqtt_subscribe(rt_uint8_t link_id, const char *topic, rt_uint8_t qos)
{
    char cmd[256];
    rt_snprintf(cmd, sizeof(cmd),
                "AT+MQTTSUB=%d,\"%s\",%d",
                link_id, topic, qos);
    return esp8266_send_at_cmd(cmd, 10000, NULL);
}

esp8266_err_t esp8266_mqtt_publish(rt_uint8_t link_id, const char *topic,
                                   const char *payload, rt_uint8_t qos, rt_uint8_t retain)
{
    char cmd[1024];
    rt_snprintf(cmd, sizeof(cmd),
                "AT+MQTTPUB=%d,\"%s\",\"%s\",%d,%d",
                link_id, topic, payload, qos, retain);
    return esp8266_send_at_cmd(cmd, 10000, NULL);
}

void esp8266_set_mqtt_msg_cb(mqtt_msg_cb_t cb)
{
    esp8266_dev.mqtt_msg_cb = cb;
}