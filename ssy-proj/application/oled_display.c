#include "oled_display.h"
#include "bsp_oled.h"
#include "bsp_oled_fonts.h"
#include "data_center.h"
#include "ui_key_handler.h" // 为了使用 ui_menu_state_t，但我们已经定义在头文件里，不需要
#include "bsp_ph_sensor.h"
#include "sensor_collector.h"

#define DBG_TAG "oled.display"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

static ui_display_state_t display_state = {0};
static rt_thread_t display_tid = RT_NULL;

ui_display_state_t *oled_get_display_state(void)
{
    return &display_state;
}

/* 绘制小图标：报警 ⚠ */
static void draw_alert_icon(rt_uint8_t x, rt_uint8_t y)
{
    bsp_oled_draw_pixel(x + 1, y, OLED_WHITE);
    bsp_oled_draw_pixel(x, y + 1, OLED_WHITE);
    bsp_oled_draw_pixel(x + 2, y + 1, OLED_WHITE);
    bsp_oled_draw_pixel(x, y + 2, OLED_WHITE);
    bsp_oled_draw_pixel(x + 2, y + 2, OLED_WHITE);
    bsp_oled_draw_pixel(x + 1, y + 3, OLED_WHITE);
    bsp_oled_draw_pixel(x + 1, y + 4, OLED_WHITE);
}

/* 绘制静音喇叭图标 🔇 */
static void draw_mute_icon(rt_uint8_t x, rt_uint8_t y)
{
    bsp_oled_draw_pixel(x, y, OLED_WHITE);
    bsp_oled_draw_pixel(x, y + 1, OLED_WHITE);
    bsp_oled_draw_pixel(x + 1, y, OLED_WHITE);
    bsp_oled_draw_pixel(x + 1, y + 1, OLED_WHITE);
    bsp_oled_draw_pixel(x + 2, y + 1, OLED_WHITE);
    bsp_oled_draw_pixel(x + 2, y + 2, OLED_WHITE);
    // 斜线
    bsp_oled_draw_pixel(x + 3, y + 3, OLED_WHITE);
    bsp_oled_draw_pixel(x + 4, y + 4, OLED_WHITE);
}

/* 绘制WiFi图标 */
static void draw_wifi_icon(rt_uint8_t x, rt_uint8_t y, rt_bool_t connected)
{
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 5; j++)
        {
            if (i == 0 && j >= 1)
                bsp_oled_draw_pixel(x + i, y + j, connected ? OLED_WHITE : OLED_BLACK);
            else if (i == 1 && j >= 2)
                bsp_oled_draw_pixel(x + i, y + j, connected ? OLED_WHITE : OLED_BLACK);
            else if (i == 2 && j >= 3)
                bsp_oled_draw_pixel(x + i, y + j, connected ? OLED_WHITE : OLED_BLACK);
        }
}

/* 绘制各页面 */
static void draw_overview(device_data_t *data)
{
    char buf[32];
    bsp_oled_set_cursor(0, 12);
    rt_snprintf(buf, sizeof(buf), "TURB:%.1f NTU", data->turbidity);
    bsp_oled_write_string(buf, Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(0, 28);
    rt_snprintf(buf, sizeof(buf), "pH:%.2f", data->ph);
    bsp_oled_write_string(buf, Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(0, 44);
    rt_snprintf(buf, sizeof(buf), "TEMP:%.1f C", data->temperature);
    bsp_oled_write_string(buf, Font_7x10, OLED_WHITE);
}

static void draw_detail(rt_uint8_t page, device_data_t *data, ui_display_state_t *state)
{
    char buf[32];
    float val, alarm_low, alarm_high;
    rt_bool_t alarm, muted;

    switch (page)
    {
    case PAGE_TURBIDITY:
        val = data->turbidity;
        alarm_low = data->turb_high;
        alarm_high = data->turb_high;
        alarm = data->alarm_turb;
        muted = data->buzzer_muted_turb || data->buzzer_muted_global;
        rt_snprintf(buf, sizeof(buf), "NTU %.1f", val);
        break;
    case PAGE_PH:
        val = data->ph;
        alarm_low = data->ph_low;
        alarm_high = data->ph_high;
        alarm = data->alarm_ph;
        muted = data->buzzer_muted_ph || data->buzzer_muted_global;
        rt_snprintf(buf, sizeof(buf), "PH %.2f", val);
        break;
    case PAGE_TEMPERATURE:
        val = data->temperature;
        alarm_low = data->temp_low;
        alarm_high = data->temp_high;
        alarm = data->alarm_temp;
        muted = data->buzzer_muted_temp || data->buzzer_muted_global;
        rt_snprintf(buf, sizeof(buf), "TEMP %.3f", val);
        break;
    default:
        return;
    }

    bsp_oled_set_cursor(0, 16);
    bsp_oled_write_string(buf, Font_11x18, OLED_WHITE);

    // 阈值行
    bsp_oled_set_cursor(0, 46);
    if (page == PAGE_TURBIDITY)
        rt_snprintf(buf, sizeof(buf), "Alarm:>%.0f", alarm_low);
    else
        rt_snprintf(buf, sizeof(buf), "%.1f-%.1f", alarm_low, alarm_high);
    bsp_oled_write_string(buf, Font_6x8, OLED_WHITE);

    // 报警图标
    if (alarm)
    {
        if (muted)
        {
            draw_mute_icon(118, 2);
        }
        else
        {
            draw_alert_icon(118, 2);
        }
    }
    // ★ 只在温度页面显示精度
    if (page == PAGE_TEMPERATURE)
    {
        bsp_oled_set_cursor(0, 54);
        rt_uint8_t acc = data->ds18b20_accuracy;
        switch (acc)
        {
        case RT_SENSOR_MODE_ACCURACY_HIGHEST:
            rt_snprintf(buf, sizeof(buf), "Acc:12bit(0.0625)");
            break;
        case RT_SENSOR_MODE_ACCURACY_HIGH:
            rt_snprintf(buf, sizeof(buf), "Acc:11bit(0.125)");
            break;
        case RT_SENSOR_MODE_ACCURACY_MEDIUM:
            rt_snprintf(buf, sizeof(buf), "Acc:10bit(0.25)");
            break;
        default:
            rt_snprintf(buf, sizeof(buf), "Acc: 9bit(0.5)");
            break;
        }
        bsp_oled_write_string(buf, Font_6x8, OLED_WHITE);
    }
}

static void draw_menu(ui_display_state_t *state)
{
    const char *items[] = {"Turb High", "pH Low", "pH High", "Temp Low", "Temp High"};
    char buf[32];
    for (int i = 0; i < 5; i++)
    {
        bsp_oled_set_cursor(0, 10 + i * 10);
        if (i == state->menu_cursor)
        {
            rt_snprintf(buf, sizeof(buf), ">%s", items[i]);
        }
        else
        {
            rt_snprintf(buf, sizeof(buf), " %s", items[i]);
        }
        bsp_oled_write_string(buf, Font_6x8, OLED_WHITE);
    }
}

static void draw_edit(ui_display_state_t *state)
{
    const char *names[] = {"Turb High", "pH Low", "pH High", "Temp Low", "Temp High"};
    char buf[32];
    bsp_oled_set_cursor(0, 16);
    rt_snprintf(buf, sizeof(buf), "%s:", names[state->edit_item]);
    bsp_oled_write_string(buf, Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(0, 32);
    rt_snprintf(buf, sizeof(buf), "%.1f", state->edit_value);
    bsp_oled_write_string(buf, Font_11x18, OLED_WHITE);
    bsp_oled_set_cursor(0, 52);
    bsp_oled_write_string("OK save  ESC cancel", Font_6x8, OLED_WHITE);
}

static void draw_buzzer_ctrl(device_data_t *data)
{
    bsp_oled_set_cursor(0, 16);
    bsp_oled_write_string("Buzzer Control", Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(0, 36);
    if (data->buzzer_muted_global)
    {
        bsp_oled_write_string("[MUTED] Triple OK", Font_7x10, OLED_WHITE);
        draw_mute_icon(110, 0);
    }
    else
    {
        bsp_oled_write_string("[ACTIVE] Triple OK", Font_7x10, OLED_WHITE);
    }
}

static void draw_system_status(device_data_t *data)
{
    char buf[32];
    bsp_oled_set_cursor(0, 12);
    bsp_oled_write_string("WiFi:", Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(48, 12);
    bsp_oled_write_string(data->wifi_ok ? "OK" : "UN-LINK", Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(0, 28);
    bsp_oled_write_string("MQTT:", Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(48, 28);
    bsp_oled_write_string(data->mqtt_ok ? "OK" : "UN-LINK", Font_7x10, OLED_WHITE);
    bsp_oled_set_cursor(0, 44);
    rt_snprintf(buf, sizeof(buf), "Pub: %d", data->publish_cnt);
    bsp_oled_write_string(buf, Font_6x8, OLED_WHITE);
}
static void draw_calib_ph(ui_display_state_t *state)
{
    char buf[32];
    bsp_oled_set_cursor(0, 16);
    if (state->calib_step == 0)
    {
        rt_snprintf(buf, sizeof(buf), "Calib PH4.00");
    }
    else
    {
        rt_snprintf(buf, sizeof(buf), "Calib PH7.00");
    }
    bsp_oled_write_string(buf, Font_7x10, OLED_WHITE);

    bsp_oled_set_cursor(0, 32);
    rt_snprintf(buf, sizeof(buf), "Volt:%.3fV", state->calib_voltage);
    bsp_oled_write_string(buf, Font_11x18, OLED_WHITE);

    bsp_oled_set_cursor(0, 52);
    bsp_oled_write_string("OK save  ESC cancel", Font_6x8, OLED_WHITE);
}
static void display_thread_entry(void *parameter)
{
    device_data_t data;
    rt_tick_t last_tick = rt_tick_get();
    bsp_oled_fill(OLED_BLACK);
    bsp_oled_update_screen();

    while (1)
    {
        // 定时刷新：500ms
        if (rt_tick_get() - last_tick > rt_tick_from_millisecond(500) || display_state.need_update)
        {
            last_tick = rt_tick_get();
            data_center_get_all(&data);
            bsp_oled_fill(OLED_BLACK);

            // 状态栏
            draw_wifi_icon(0, 1, data.wifi_ok);
            bsp_oled_set_cursor(8, 1);
            bsp_oled_write_string(data.mqtt_ok ? "M:OK" : "M:--", Font_6x8, OLED_WHITE);

            if (display_state.menu_state == UI_STATE_CALIB_PH)
            {
                rt_device_t ph_dev = rt_device_find(PH_SENSOR_NAME);
                if (ph_dev)
                {
                    rt_sensor_float_t voltage;
                    rt_device_control(ph_dev, PH_SENSOR_CTRL_GET_VOLTAGE, &voltage);
                    display_state.calib_voltage = voltage;
                }
            }
            // 根据状态绘制不同内容
            switch (display_state.menu_state)
            {
            case UI_STATE_NORMAL:
                if (display_state.current_page == PAGE_OVERVIEW)
                    draw_overview(&data);
                else if (display_state.current_page >= PAGE_TURBIDITY && display_state.current_page <= PAGE_TEMPERATURE)
                    draw_detail(display_state.current_page, &data, &display_state);
                else if (display_state.current_page == PAGE_BUZZER_CTRL)
                    draw_buzzer_ctrl(&data);
                else if (display_state.current_page == PAGE_SYSTEM_STATUS)
                    draw_system_status(&data);
                break;
            case UI_STATE_MENU_MAIN:
                draw_menu(&display_state);
                break;
            case UI_STATE_EDIT_VALUE:
                draw_edit(&display_state);
                break;
            case UI_STATE_CALIB_PH:
                draw_calib_ph(&display_state);
                break;
            }

            bsp_oled_update_screen();
            display_state.need_update = RT_FALSE;
        }
        rt_thread_mdelay(100); // 100ms 检测一次
    }
}

int oled_display_init(void)
{
    if (bsp_oled_init() != OLED_OK)
        return -RT_ERROR;
    display_state.current_page = PAGE_OVERVIEW;
    display_state.need_update = RT_TRUE;
    display_state.menu_state = UI_STATE_NORMAL;
    display_tid = rt_thread_create("oled_disp", display_thread_entry, RT_NULL, 1024, 21, 10);
    if (display_tid)
    {
        rt_thread_startup(display_tid);
        return RT_EOK;
    }
    return -RT_ERROR;
}