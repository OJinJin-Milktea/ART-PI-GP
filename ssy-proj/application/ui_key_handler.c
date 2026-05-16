#include "ui_key_handler.h"
#include "bsp_key.h"
#include "data_center.h"
#include "oled_display.h"
#include <string.h>

#define DBG_TAG "ui.key"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/* 菜单项索引 */
#define MENU_TURB_HIGH 0
#define MENU_PH_LOW 1
#define MENU_PH_HIGH 2
#define MENU_TEMP_LOW 3
#define MENU_TEMP_HIGH 4
#define MENU_COUNT 5

static rt_thread_t key_tid = RT_NULL;
static rt_device_t key_dev = RT_NULL;
static rt_uint32_t last_confirm_tick = 0;
static rt_uint8_t confirm_count = 0;

static void apply_thresholds(void)
{
    float turb_h, ph_l, ph_h, temp_l, temp_h;
    data_center_get_thresholds(&turb_h, &ph_l, &ph_h, &temp_l, &temp_h);
    ui_display_state_t *disp = oled_get_display_state();
    switch (disp->edit_item)
    {
    case MENU_TURB_HIGH:
        turb_h = disp->edit_value;
        break;
    case MENU_PH_LOW:
        ph_l = disp->edit_value;
        break;
    case MENU_PH_HIGH:
        ph_h = disp->edit_value;
        break;
    case MENU_TEMP_LOW:
        temp_l = disp->edit_value;
        break;
    case MENU_TEMP_HIGH:
        temp_h = disp->edit_value;
        break;
    }
    data_center_set_thresholds(turb_h, ph_l, ph_h, temp_l, temp_h);
    LOG_I("Thresholds saved");
}

static void enter_edit_mode(rt_uint8_t item)
{
    float turb_h, ph_l, ph_h, temp_l, temp_h;
    data_center_get_thresholds(&turb_h, &ph_l, &ph_h, &temp_l, &temp_h);
    ui_display_state_t *disp = oled_get_display_state();
    disp->edit_item = item;
    switch (item)
    {
    case MENU_TURB_HIGH:
        disp->edit_value = turb_h;
        break;
    case MENU_PH_LOW:
        disp->edit_value = ph_l;
        break;
    case MENU_PH_HIGH:
        disp->edit_value = ph_h;
        break;
    case MENU_TEMP_LOW:
        disp->edit_value = temp_l;
        break;
    case MENU_TEMP_HIGH:
        disp->edit_value = temp_h;
        break;
    }
    disp->menu_state = UI_STATE_EDIT_VALUE;
    disp->need_update = RT_TRUE;
    LOG_I("Enter edit mode for item %d", item);
}

static void handle_triple_click(device_data_t *data, ui_display_state_t *disp)
{
    switch (disp->current_page)
    {
    case PAGE_TURBIDITY:
        if (data->alarm_turb)
        {
            data_center_set_muted_turb(!data->buzzer_muted_turb);
            LOG_I("Turbidity alarm muted: %d", !data->buzzer_muted_turb);
        }
        break;
    case PAGE_PH:
        if (data->alarm_ph)
        {
            data_center_set_muted_ph(!data->buzzer_muted_ph);
            LOG_I("PH alarm muted: %d", !data->buzzer_muted_ph);
        }
        break;
    case PAGE_TEMPERATURE:
        if (data->alarm_temp)
        {
            data_center_set_muted_temp(!data->buzzer_muted_temp);
            LOG_I("Temp alarm muted: %d", !data->buzzer_muted_temp);
        }
        break;
    case PAGE_BUZZER_CTRL:
        data_center_set_muted_global(!data->buzzer_muted_global);
        LOG_I("Global buzzer muted: %d", !data->buzzer_muted_global);
        break;
    }
    disp->need_update = RT_TRUE;
}

static void key_thread_entry(void *parameter) {
    struct bsp_key_event event;
    ui_display_state_t *disp = oled_get_display_state();
    rt_tick_t now;
    device_data_t data;

    while (1) {
        if (rt_device_read(key_dev, 0, &event, sizeof(event)) != sizeof(event)) continue;
        now = rt_tick_get();

        switch (disp->menu_state) {
        case UI_STATE_NORMAL:
            // 处理上下键切换页面（单击）
            if (event.event == BSP_KEY_EVENT_PRESSED) {
                if (event.key == BSP_KEY_UP && disp->current_page > 0) {
                    disp->current_page--;
                    disp->need_update = RT_TRUE;
                } else if (event.key == BSP_KEY_DOWN && disp->current_page < PAGE_MAX-1) {
                    disp->current_page++;
                    disp->need_update = RT_TRUE;
                }
            }
            // 长按OK进入菜单
            else if (event.event == BSP_KEY_EVENT_LONG_PRESS && event.key == BSP_KEY_OK) {
                disp->menu_state = UI_STATE_MENU_MAIN;
                disp->menu_cursor = 0;
                disp->need_update = RT_TRUE;
                LOG_I("Enter main menu");
            }
            // 三击检测（单击OK）
            else if (event.event == BSP_KEY_EVENT_PRESSED && event.key == BSP_KEY_OK) {
                if (now - last_confirm_tick < 600) {
                    confirm_count++;
                } else {
                    confirm_count = 1;
                }
                last_confirm_tick = now;
                if (confirm_count >= 3) {
                    data_center_get_all(&data);
                    handle_triple_click(&data, disp);
                    confirm_count = 0;
                }
            }
            break;

        case UI_STATE_MENU_MAIN:
            if (event.event == BSP_KEY_EVENT_PRESSED) {
                if (event.key == BSP_KEY_UP && disp->menu_cursor > 0) {
                    disp->menu_cursor--;
                    disp->need_update = RT_TRUE;
                } else if (event.key == BSP_KEY_DOWN && disp->menu_cursor < MENU_COUNT-1) {
                    disp->menu_cursor++;
                    disp->need_update = RT_TRUE;
                } else if (event.key == BSP_KEY_OK) {
                    enter_edit_mode(disp->menu_cursor);
                } else if (event.key == BSP_KEY_ESC) {
                    disp->menu_state = UI_STATE_NORMAL;
                    disp->need_update = RT_TRUE;
                    LOG_I("Exit menu");
                }
            }
            break;

        case UI_STATE_EDIT_VALUE:
            // 上下键调整数值（单击或连续）
            if ((event.event == BSP_KEY_EVENT_PRESSED || event.event == BSP_KEY_EVENT_CONTINUOUS) &&
                (event.key == BSP_KEY_UP || event.key == BSP_KEY_DOWN)) {
                if (event.key == BSP_KEY_UP) {
                    disp->edit_value += 0.1f;
                } else {
                    disp->edit_value -= 0.1f;
                }
                // 范围限制
                if (disp->edit_item == MENU_TURB_HIGH && disp->edit_value < 0) disp->edit_value = 0;
                if (disp->edit_item >= MENU_PH_LOW && disp->edit_item <= MENU_PH_HIGH) {
                    if (disp->edit_value < 0) disp->edit_value = 0;
                    if (disp->edit_value > 14) disp->edit_value = 14;
                }
                if (disp->edit_item >= MENU_TEMP_LOW) {
                    if (disp->edit_value < -10) disp->edit_value = -10;
                    if (disp->edit_value > 50) disp->edit_value = 50;
                }
                disp->need_update = RT_TRUE;
            }
            // 确认保存
            else if (event.event == BSP_KEY_EVENT_PRESSED && event.key == BSP_KEY_OK) {
                apply_thresholds();
                disp->menu_state = UI_STATE_MENU_MAIN;
                disp->need_update = RT_TRUE;
                LOG_I("Threshold saved");
            }
            // 取消返回
            else if (event.event == BSP_KEY_EVENT_PRESSED && event.key == BSP_KEY_ESC) {
                disp->menu_state = UI_STATE_NORMAL;
                disp->need_update = RT_TRUE;
                LOG_I("Edit cancelled, back to normal");
            }
            break;
        }
    }
}
int ui_key_handler_init(void)
{
    key_dev = rt_device_find(BSP_KEY_DEVICE_NAME);
    if (!key_dev || rt_device_open(key_dev, RT_DEVICE_FLAG_RDONLY) != RT_EOK)
    {
        LOG_E("Open key device failed");
        return -RT_ERROR;
    }
    key_tid = rt_thread_create("ui_key", key_thread_entry, RT_NULL, 1024, 20, 10);
    if (key_tid)
    {
        rt_thread_startup(key_tid);
        return RT_EOK;
    }
    return -RT_ERROR;
}