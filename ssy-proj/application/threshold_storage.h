#ifndef __THRESHOLD_STORAGE_H__
#define __THRESHOLD_STORAGE_H__
#include <rtthread.h>
int threshold_storage_init(void);
void load_thresholds(void);
void save_thresholds(void);
#endif