#ifndef __SENSOR_COLLECTOR_H__
#define __SENSOR_COLLECTOR_H__

#include <rtthread.h>
#ifdef __cplusplus
extern "C" {
#endif


/* 传感器设备名称 */
#define TURBIDITY_SENSOR_NAME "du-tsw30"
#define PH_SENSOR_NAME "Noneph0"
#define TEMP_SENSOR_NAME "tm-ds18b20" /* 使用DS18B20作为主温度 */
#define PH_TEMP_SENSOR_NAME "tm-pht0" /* 用于PH温度补偿 */

int sensor_collector_init(void);


#ifdef __cplusplus
}
#endif

#endif /* __SENSOR_COLLECTOR_H__ */