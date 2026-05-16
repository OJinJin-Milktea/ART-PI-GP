#include "threshold_storage.h"
#include "data_center.h"
#include <stm32h7xx.h>

#define THRESHOLD_SECTOR   FLASH_SECTOR_7
#define THRESHOLD_ADDR     0x081E0000

typedef struct {
    float turb_high, ph_low, ph_high, temp_low, temp_high;
    uint32_t magic;
} threshold_store_t;

#define MAGIC_NUMBER 0xA5A5A5A5

static threshold_store_t store;

void load_thresholds(void) {
    threshold_store_t *p = (threshold_store_t *)THRESHOLD_ADDR;
    if (p->magic == MAGIC_NUMBER) {
        data_center_set_thresholds(p->turb_high, p->ph_low, p->ph_high, p->temp_low, p->temp_high);
    }
}

void save_thresholds(void) {
    float turb_h, ph_l, ph_h, temp_l, temp_h;
    data_center_get_thresholds(&turb_h, &ph_l, &ph_h, &temp_l, &temp_h);
    store.turb_high = turb_h;
    store.ph_low = ph_l;
    store.ph_high = ph_h;
    store.temp_low = temp_l;
    store.temp_high = temp_h;
    store.magic = MAGIC_NUMBER;

    HAL_FLASH_Unlock();
    // STM32H750 单 Bank，电压范围 VOLTAGE_RANGE_3 (2.7V-3.6V)
    FLASH_Erase_Sector(THRESHOLD_SECTOR, FLASH_BANK_1, FLASH_VOLTAGE_RANGE_3);
    for (int i=0; i<sizeof(threshold_store_t)/4; i++) {
        // H7 使用 FLASH_TYPEPROGRAM_FLASHWORD (256位写)
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD, THRESHOLD_ADDR + i*4, ((uint32_t*)&store)[i]);
    }
    HAL_FLASH_Lock();
}

int threshold_storage_init(void) {
    load_thresholds();
    return RT_EOK;
}