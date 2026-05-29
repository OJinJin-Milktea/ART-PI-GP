#include "ui_key_handler.h"
#include "bsp_key.h"
#include "data_center.h"
#include "oled_display.h"
#include <string.h>
#include "sensor_collector.h"
#include "bsp_ph_sensor.h"

#define DBG_TAG "ui.key"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>
static rt_uint8_t accuracy_arg __attribute__((aligned(16)));

/* 菜单项索引 */
#define MENU_TURB_HIGH 0
#define MENU_PH_LOW 1
#define MENU_PH_HIGH 2
#define MENU_TEMP_LOW 3
#define MENU_TEMP_HIGH 4
#define MENU_COUNT 5

static rt_thread_t key_tid = RT_NULL;
static rt_device_t key_dev = RT_NULL;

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

static void key_thread_entry(void *parameter)
{
    struct bsp_key_event event;
    ui_display_state_t *disp = oled_get_display_state();
    device_data_t data;

    while (1)
    {
        if (rt_device_read(key_dev, 0, &event, sizeof(event)) != sizeof(event))
            continue;

        switch (disp->menu_state)
        {
        case UI_STATE_NORMAL:
            // 上下键切换页面
            if (event.event == BSP_KEY_EVENT_PRESSED)
            {
                if (event.key == BSP_KEY_UP && disp->current_page > 0)
                {
                    disp->current_page--;
                    disp->need_update = RT_TRUE;
                }
                else if (event.key == BSP_KEY_DOWN && disp->current_page < PAGE_MAX - 1)
                {
                    disp->current_page++;
                    disp->need_update = RT_TRUE;
                }
                // ESC 键：切换对应报警的静音状态
                else if (event.key == BSP_KEY_ESC)
                {
                    data_center_get_all(&data); // 获取最新状态
                    switch (disp->current_page)
                    {
                    case PAGE_TURBIDITY:
                        if (data.alarm_turb)
                        { // 仅在确实报警时可切换
                            data_center_set_muted_turb(!data.buzzer_muted_turb);
                            LOG_I("Turbidity mute toggled: %d", !data.buzzer_muted_turb);
                        }
                        break;
                    case PAGE_PH:
                        if (data.alarm_ph)
                        {
                            data_center_set_muted_ph(!data.buzzer_muted_ph);
                            LOG_I("pH mute toggled: %d", !data.buzzer_muted_ph);
                        }
                        break;
                    case PAGE_TEMPERATURE:
                        if (data.alarm_temp)
                        {
                            data_center_set_muted_temp(!data.buzzer_muted_temp);
                            LOG_I("Temp mute toggled: %d", !data.buzzer_muted_temp);
                        }
                        break;
                    case PAGE_BUZZER_CTRL:
                        // 全局静音无需报警条件
                        data_center_set_muted_global(!data.buzzer_muted_global);
                        LOG_I("Global mute toggled: %d", !data.buzzer_muted_global);
                        break;
                    default:
                        break;
                    }
                    disp->need_update = RT_TRUE; // 触发刷新
                }
                else if (event.key == BSP_KEY_OK)
                {
                    if (disp->current_page == PAGE_TEMPERATURE)
                    {
                        rt_uint8_t acc = data_center_get_ds18b20_accuracy();
                        rt_uint8_t next_acc;
                        switch (acc)
                        {
                        case RT_SENSOR_MODE_ACCURACY_HIGHEST:
                            next_acc = RT_SENSOR_MODE_ACCURACY_HIGH;
                            break;
                        case RT_SENSOR_MODE_ACCURACY_HIGH:
                            next_acc = RT_SENSOR_MODE_ACCURACY_MEDIUM;
                            break;
                        case RT_SENSOR_MODE_ACCURACY_MEDIUM:
                            next_acc = RT_SENSOR_MODE_ACCURACY_LOW;
                            break;
                        default:
                            next_acc = RT_SENSOR_MODE_ACCURACY_HIGHEST;
                            break;
                        }
                        // 使用静态对齐变量传递，避免栈地址低4位非法
                        accuracy_arg = next_acc;
                        rt_device_t ds18b20_dev = rt_device_find(TEMP_SENSOR_NAME);
                        if (ds18b20_dev)
                        {
                            rt_device_control(ds18b20_dev, RT_SENSOR_CTRL_SET_ACCURACY_MODE, &accuracy_arg);
                            data_center_set_ds18b20_accuracy(next_acc);
                            disp->need_update = RT_TRUE;
                            LOG_I("DS18B20 accuracy changed to %d", next_acc);
                        }
                    }
                    else if (disp->current_page == PAGE_PH)
                    {
                        // 进入PH标定
                        disp->menu_state = UI_STATE_CALIB_PH;
                        disp->calib_step = 0;
                        disp->need_update = RT_TRUE;
                        LOG_I("Enter PH calibration");
                    }
                }
            }
            // 长按 OK 进入菜单
            else if (event.event == BSP_KEY_EVENT_LONG_PRESS && event.key == BSP_KEY_OK)
            {
                disp->menu_state = UI_STATE_MENU_MAIN;
                disp->menu_cursor = 0;
                disp->need_update = RT_TRUE;
                LOG_I("Enter main menu");
            }
            break;

        case UI_STATE_MENU_MAIN:
            // 原有菜单逻辑（上下移动、OK 进入编辑、ESC 退出）
            if (event.event == BSP_KEY_EVENT_PRESSED)
            {
                if (event.key == BSP_KEY_UP && disp->menu_cursor > 0)
                {
                    disp->menu_cursor--;
                    disp->need_update = RT_TRUE;
                }
                else if (event.key == BSP_KEY_DOWN && disp->menu_cursor < 4)
                { // MENU_COUNT-1
                    disp->menu_cursor++;
                    disp->need_update = RT_TRUE;
                }
                else if (event.key == BSP_KEY_OK)
                {
                    enter_edit_mode(disp->menu_cursor);
                }
                else if (event.key == BSP_KEY_ESC)
                {
                    disp->menu_state = UI_STATE_NORMAL;
                    disp->need_update = RT_TRUE;
                    LOG_I("Exit menu");
                }
            }
            break;

        case UI_STATE_EDIT_VALUE:
            // 原有编辑逻辑（上下改值、OK 保存、ESC 取消）
            if ((event.event == BSP_KEY_EVENT_PRESSED || event.event == BSP_KEY_EVENT_CONTINUOUS) &&
                (event.key == BSP_KEY_UP || event.key == BSP_KEY_DOWN))
            {
                if (event.key == BSP_KEY_UP)
                    disp->edit_value += 0.1f;
                else
                    disp->edit_value -= 0.1f;
                // 范围限制（同原代码）
                if (disp->edit_item == MENU_TURB_HIGH && disp->edit_value < 0)
                    disp->edit_value = 0;
                if (disp->edit_item >= MENU_PH_LOW && disp->edit_item <= MENU_PH_HIGH)
                {
                    if (disp->edit_value < 0)
                        disp->edit_value = 0;
                    if (disp->edit_value > 14)
                        disp->edit_value = 14;
                }
                if (disp->edit_item >= MENU_TEMP_LOW)
                {
                    if (disp->edit_value < -10)
                        disp->edit_value = -10;
                    if (disp->edit_value > 50)
                        disp->edit_value = 50;
                }
                disp->need_update = RT_TRUE;
            }
            else if (event.event == BSP_KEY_EVENT_PRESSED && event.key == BSP_KEY_OK)
            {
                apply_thresholds();
                disp->menu_state = UI_STATE_MENU_MAIN;
                disp->need_update = RT_TRUE;
                LOG_I("Threshold saved");
            }
            else if (event.event == BSP_KEY_EVENT_PRESSED && event.key == BSP_KEY_ESC)
            {
                disp->menu_state = UI_STATE_NORMAL;
                disp->need_update = RT_TRUE;
                LOG_I("Edit cancelled, back to normal");
            }
            break;

        case UI_STATE_CALIB_PH:
            if (event.event == BSP_KEY_EVENT_PRESSED)
            {
                if (event.key == BSP_KEY_ESC)
                {
                    // 退出标定，返回正常浏览
                    disp->menu_state = UI_STATE_NORMAL;
                    disp->need_update = RT_TRUE;
                    LOG_I("Exit PH calibration");
                }
                else if (event.key == BSP_KEY_OK)
                {
                    // 获取当前电压
                    rt_device_t ph_dev = rt_device_find("ph0");
                    rt_sensor_float_t voltage = 0;
                    if (ph_dev)
                    {
                        rt_device_control(ph_dev, PH_SENSOR_CTRL_GET_VOLTAGE, &voltage);
                    }
                    if (disp->calib_step == 0)
                    {
                        // 标定PH4
                        if (ph_dev)
                        {
                            rt_device_control(ph_dev, PH_SENSOR_CTRL_CALIB_PH4, RT_NULL);
                            LOG_I("Calibrated PH4 at %.3fV", voltage);
                        }
                        // 进入PH7标定
                        disp->calib_step = 1;
                        disp->need_update = RT_TRUE;
                    }
                    else
                    {
                        // 标定PH7
                        if (ph_dev)
                        {
                            rt_device_control(ph_dev, PH_SENSOR_CTRL_CALIB_PH7, RT_NULL);
                            LOG_I("Calibrated PH7 at %.3fV", voltage);
                        }
                        // 完成，返回正常
                        disp->menu_state = UI_STATE_NORMAL;
                        disp->need_update = RT_TRUE;
                        LOG_I("PH calibration finished");
                    }
                }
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