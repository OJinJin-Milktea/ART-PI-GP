#include "main_application.h"
#include "data_center.h"
#include "sensor_collector.h"
#include "mqtt_publisher.h"
#include "oled_display.h"
#include "ui_key_handler.h"
#include "alarm_monitor.h"
#include "threshold_storage.h"

#include <rtdbg.h>
#define DBG_TAG "main.app"
#define DBG_LVL DBG_INFO

int main_application_init(void) {
    /* 初始化数据中心并加载Flash阈值 */
    data_center_init();
    threshold_storage_init();   /* 加载阈值到数据中心 */

    /* 启动应用线程 */
    sensor_collector_init();
    //alarm_monitor_init();
    mqtt_publisher_init();
    oled_display_init();
    ui_key_handler_init();

    LOG_I("All application threads started");
    return RT_EOK;
}

/* 自动启动 */
INIT_APP_EXPORT(main_application_init);