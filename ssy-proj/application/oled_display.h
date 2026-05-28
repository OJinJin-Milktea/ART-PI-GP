#ifndef __OLED_DISPLAY_H__
#define __OLED_DISPLAY_H__
#include <rtthread.h>

#define PAGE_OVERVIEW       0
#define PAGE_TURBIDITY      1
#define PAGE_PH             2
#define PAGE_TEMPERATURE    3
#define PAGE_SYSTEM_STATUS  4
#define PAGE_BUZZER_CTRL    5   // 新增蜂鸣器全局控制页
#define PAGE_MAX            6

/* 菜单状态 */
typedef enum {
    UI_STATE_NORMAL = 0,
    UI_STATE_MENU_MAIN,
    UI_STATE_EDIT_VALUE,
    UI_STATE_CALIB_PH        // 新增
} ui_menu_state_t;

/* 界面状态结构体 */
typedef struct {
    rt_uint8_t  current_page;
    rt_bool_t   need_update;

    /* 菜单与编辑 */
    ui_menu_state_t menu_state;     // 当前菜单状态
    rt_uint8_t      menu_cursor;    // 菜单光标
    rt_uint8_t      edit_item;      // 正在编辑的项索引
    float           edit_value;     // 编辑中的临时值

    /* 蜂鸣器全局静音状态（仅用于显示，实际控制走数据中心） */
    rt_bool_t       global_muted_display;
    /*标定PH*/
    rt_uint8_t  calib_step;      // 0:PH4, 1:PH7
    float       calib_voltage;   // 实时电压显示
} ui_display_state_t;

ui_display_state_t* oled_get_display_state(void);
int oled_display_init(void);
#endif