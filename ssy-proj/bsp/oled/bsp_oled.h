/*
 * Copyright (c) 2026, RT-Thread Community
 *
 * SPDX-License-Identifier: MIT
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-05-15     RT-Thread    适配RT-Thread 5.x主线+ART-Pi H750
 *                             仅保留软件I2C，重构为BSP标准驱动
 */

#ifndef __BSP_OLED_H__
#define __BSP_OLED_H__

#include <rtthread.h>
#include <rtdevice.h>


#ifdef __cplusplus
extern "C" {
#endif

/*************************** 配置项 ***************************/
// 屏幕尺寸配置(默认128x64，如需128x32修改此处)
#define BSP_OLED_WIDTH          128
#define BSP_OLED_HEIGHT         64

// I2C配置(对应ART-Pi软件I2C2)
#define BSP_OLED_I2C_BUS_NAME   "i2c2"    // 软件I2C总线名
#define BSP_OLED_I2C_ADDR       0x3C      // OLED默认地址(0x3C/0x3D)

// 显示效果配置(注释掉关闭)
// #define BSP_OLED_MIRROR_VERT    // 垂直镜像
// #define BSP_OLED_MIRROR_HORIZ   // 水平镜像
// #define BSP_OLED_INVERSE_COLOR  // 反色显示

// 字体包含配置(注释掉不编译，节省Flash)
#define BSP_OLED_INCLUDE_FONT_6x8
#define BSP_OLED_INCLUDE_FONT_7x10
#define BSP_OLED_INCLUDE_FONT_11x18
// #define BSP_OLED_INCLUDE_FONT_16x26
/*************************************************************/

// 显存缓冲区大小(自动计算)
#define BSP_OLED_BUFFER_SIZE    (BSP_OLED_WIDTH * BSP_OLED_HEIGHT / 8)

// 颜色定义
typedef enum {
    OLED_BLACK = 0x00,  // 熄灭像素
    OLED_WHITE = 0x01   // 点亮像素
} oled_color_t;

// 错误码定义
typedef enum {
    OLED_OK     = RT_EOK,
    OLED_ERROR  = RT_ERROR
} oled_err_t;

// 屏幕状态结构体
typedef struct {
    rt_uint16_t current_x;    // 当前光标X坐标
    rt_uint16_t current_y;    // 当前光标Y坐标
    rt_uint8_t  inverted;     // 是否反色
    rt_uint8_t  initialized;  // 是否已初始化
    rt_uint8_t  display_on;   // 屏幕是否开启
} oled_dev_t;

// 字体定义结构体(字模文件使用)
typedef struct {
    const rt_uint8_t  width;   // 字体宽度(像素)
    const rt_uint8_t  height;  // 字体高度(像素)
    const rt_uint16_t *data;   // 字模数据指针
} oled_font_t;

/*************************** 对外API ***************************/
/**
 * @brief 初始化OLED屏幕
 * @return 0=成功，其他=失败
 */
rt_err_t bsp_oled_init(void);

/**
 * @brief 全屏填充指定颜色
 * @param color 填充颜色(OLED_BLACK/OLED_WHITE)
 */
void bsp_oled_fill(oled_color_t color);

/**
 * @brief 将显存缓冲区内容刷新到屏幕
 */
void bsp_oled_update_screen(void);

/**
 * @brief 绘制单个像素
 * @param x X坐标(0~127)
 * @param y Y坐标(0~63)
 * @param color 像素颜色
 */
void bsp_oled_draw_pixel(rt_uint8_t x, rt_uint8_t y, oled_color_t color);

/**
 * @brief 设置文字光标位置
 * @param x X坐标
 * @param y Y坐标
 */
void bsp_oled_set_cursor(rt_uint8_t x, rt_uint8_t y);

/**
 * @brief 显示单个ASCII字符
 * @param ch 要显示的字符(32~126)
 * @param font 字体(Font_6x8/Font_7x10/Font_11x18/Font_16x26)
 * @param color 字符颜色
 * @return 成功返回字符本身，失败返回0
 */
char bsp_oled_write_char(char ch, oled_font_t font, oled_color_t color);

/**
 * @brief 显示字符串
 * @param str 字符串指针
 * @param font 字体
 * @param color 字符颜色
 * @return 成功返回'\0'，失败返回无法显示的字符
 */
char bsp_oled_write_string(const char *str, oled_font_t font, oled_color_t color);

/**
 * @brief 绘制直线(Bresenham算法)
 * @param x1 起点X
 * @param y1 起点Y
 * @param x2 终点X
 * @param y2 终点Y
 * @param color 线条颜色
 */
void bsp_oled_draw_line(rt_uint8_t x1, rt_uint8_t y1, rt_uint8_t x2, rt_uint8_t y2, oled_color_t color);

/**
 * @brief 绘制矩形边框
 * @param x1 左上角X
 * @param y1 左上角Y
 * @param x2 右下角X
 * @param y2 右下角Y
 * @param color 边框颜色
 */
void bsp_oled_draw_rectangle(rt_uint8_t x1, rt_uint8_t y1, rt_uint8_t x2, rt_uint8_t y2, oled_color_t color);

/**
 * @brief 设置屏幕对比度
 * @param value 对比度值(0~255，越大越亮)
 */
void bsp_oled_set_contrast(rt_uint8_t value);

/**
 * @brief 打开/关闭屏幕
 * @param on 1=打开，0=关闭
 */
void bsp_oled_set_display_on(rt_uint8_t on);

/**
 * @brief 获取屏幕开关状态
 * @return 1=开启，0=关闭
 */
rt_uint8_t bsp_oled_get_display_on(void);

#ifdef __cplusplus
}
#endif

#endif // __BSP_OLED_H__