#include "alarm_monitor.h"
#include "data_center.h"
#include "bsp_beep.h"
#include "oled_display.h"   // 新增，获取显示状态

#define DBG_TAG "alarm.monitor"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

#define MONITOR_INTERVAL_MS 1000
#define ALARM_BEEP_ON_MS 200
#define ALARM_BEEP_OFF_MS 500

static rt_thread_t monitor_tid = RT_NULL;
static rt_device_t beep_dev = RT_NULL;

static void monitor_thread_entry(void *parameter)
{
    device_data_t data;
    ui_display_state_t *disp = oled_get_display_state(); // 获取显示状态指针

    beep_dev = rt_device_find(BSP_BEEP_DEVICE_NAME);
    if (beep_dev)
        rt_device_open(beep_dev, RT_DEVICE_FLAG_RDWR);

    while (1)
    {
        data_center_get_all(&data);

        rt_bool_t turb_alarm = (data.turbidity > data.turb_high);
        rt_bool_t ph_alarm = (data.ph < data.ph_low || data.ph > data.ph_high);
        rt_bool_t temp_alarm = (data.temperature < data.temp_low || data.temperature > data.temp_high);

        // 报警消失时自动清除对应静音标志
        if (!turb_alarm && data.buzzer_muted_turb)
        {
            data_center_set_muted_turb(RT_FALSE);
        }
        if (!ph_alarm && data.buzzer_muted_ph)
        {
            data_center_set_muted_ph(RT_FALSE);
        }
        if (!temp_alarm && data.buzzer_muted_temp)
        {
            data_center_set_muted_temp(RT_FALSE);
        }

        if (disp != RT_NULL && (turb_alarm || ph_alarm || temp_alarm))
        {
            disp->need_update = RT_TRUE;
        }
        data_center_set_alarm(turb_alarm, ph_alarm, temp_alarm);

        rt_bool_t beep_on = RT_FALSE;
        if (turb_alarm && !data.buzzer_muted_global && !data.buzzer_muted_turb)
            beep_on = RT_TRUE;
        if (ph_alarm && !data.buzzer_muted_global && !data.buzzer_muted_ph)
            beep_on = RT_TRUE;
        if (temp_alarm && !data.buzzer_muted_global && !data.buzzer_muted_temp)
            beep_on = RT_TRUE;

        if (beep_on)
        {
            LOG_D("Alarm active, beep on");
            if (beep_dev)
                rt_device_control(beep_dev, BUZZER_CTL_ON, RT_NULL);
            rt_thread_mdelay(ALARM_BEEP_ON_MS);
            if (beep_dev)
                rt_device_control(beep_dev, BUZZER_CTL_OFF, RT_NULL);
            rt_thread_mdelay(ALARM_BEEP_OFF_MS);
        }
        else
        {
            if (beep_dev)
                rt_device_control(beep_dev, BUZZER_CTL_OFF, RT_NULL);
            rt_thread_mdelay(MONITOR_INTERVAL_MS);
        }
    }
}

int alarm_monitor_init(void)
{
    monitor_tid = rt_thread_create("alarm_mon", monitor_thread_entry, RT_NULL, 1024, 12, 10);
    if (monitor_tid)
    {
        rt_thread_startup(monitor_tid);
        return RT_EOK;
    }
    return -RT_ERROR;
}