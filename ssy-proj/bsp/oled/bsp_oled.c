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

#include "bsp_oled.h"
#include "bsp_oled_fonts.h"

#define DBG_TAG "bsp.oled"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

/*************************** 私有定义 ***************************/
// I2C控制字节
#define OLED_CTRL_CMD 0x00  // 命令控制字节
#define OLED_CTRL_DATA 0x40 // 数据控制字节

// 全局设备对象
static struct rt_i2c_bus_device *i2c_bus = RT_NULL;
static rt_uint8_t oled_buffer[BSP_OLED_BUFFER_SIZE];
static oled_dev_t oled_dev = {0};

/*************************** 底层I2C操作 ***************************/
/**
 * @brief 向OLED发送命令
 * @param cmd 命令字节
 */
static void oled_write_cmd(rt_uint8_t cmd)
{
    rt_uint8_t buf[2] = {OLED_CTRL_CMD, cmd};
    rt_i2c_master_send(i2c_bus, BSP_OLED_I2C_ADDR, RT_I2C_WR, buf, 2);
}

/**
 * @brief 向OLED发送数据(优化版：一次性发送)
 * @param data 数据缓冲区
 * @param len 数据长度
 */
static void oled_write_data(const rt_uint8_t *data, rt_size_t len)
{
    // 构造发送缓冲区：1字节控制字节 + len字节数据
    rt_uint8_t *buf = rt_malloc(len + 1);
    if (buf == RT_NULL)
    {
        LOG_E("malloc failed for oled data buffer");
        return;
    }

    buf[0] = OLED_CTRL_DATA;
    rt_memcpy(&buf[1], data, len);

    rt_i2c_master_send(i2c_bus, BSP_OLED_I2C_ADDR, RT_I2C_WR, buf, len + 1);
    rt_free(buf);
}

/*************************** 核心驱动实现 ***************************/
rt_err_t bsp_oled_init(void)
{
    // 查找I2C总线设备
    i2c_bus = (struct rt_i2c_bus_device *)rt_device_find(BSP_OLED_I2C_BUS_NAME);
    if (i2c_bus == RT_NULL)
    {
        LOG_E("can not find i2c bus: %s", BSP_OLED_I2C_BUS_NAME);
        return OLED_ERROR;
    }

    // 初始化屏幕状态
    oled_dev.current_x = 0;
    oled_dev.current_y = 0;
    oled_dev.inverted = 0;
    oled_dev.display_on = 1;
    oled_dev.initialized = 0;

    // 等待屏幕上电稳定
    rt_thread_mdelay(100);

    // 关闭显示
    bsp_oled_set_display_on(0);

    // 设置内存地址模式：水平寻址
    oled_write_cmd(0x20);
    oled_write_cmd(0x00);

    // 设置页起始地址
    oled_write_cmd(0xB0);

    // 设置COM输出扫描方向
#ifdef BSP_OLED_MIRROR_VERT
    oled_write_cmd(0xC0);
#else
    oled_write_cmd(0xC8);
#endif

    // 设置列地址
    oled_write_cmd(0x00);
    oled_write_cmd(0x10);

    // 设置起始行地址
    oled_write_cmd(0x40);

    // 设置对比度(默认最大)
    bsp_oled_set_contrast(0xFF);

    // 设置段重映射
#ifdef BSP_OLED_MIRROR_HORIZ
    oled_write_cmd(0xA0);
#else
    oled_write_cmd(0xA1);
#endif

    // 设置显示颜色模式
#ifdef BSP_OLED_INVERSE_COLOR
    oled_write_cmd(0xA7);
    oled_dev.inverted = 1;
#else
    oled_write_cmd(0xA6);
    oled_dev.inverted = 0;
#endif

    // 设置多路复用比
    oled_write_cmd(0xA8);
#if (BSP_OLED_HEIGHT == 32)
    oled_write_cmd(0x1F);
#elif (BSP_OLED_HEIGHT == 64)
    oled_write_cmd(0x3F);
#elif (BSP_OLED_HEIGHT == 128)
    oled_write_cmd(0x3F);
#else
#error "Unsupported OLED height! Only 32/64/128 are supported."
#endif

    // 输出跟随RAM内容
    oled_write_cmd(0xA4);

    // 设置显示偏移
    oled_write_cmd(0xD3);
    oled_write_cmd(0x00);

    // 设置时钟分频和振荡器频率
    oled_write_cmd(0xD5);
    oled_write_cmd(0xF0);

    // 设置预充电周期
    oled_write_cmd(0xD9);
    oled_write_cmd(0x22);

    // 设置COM引脚硬件配置
    oled_write_cmd(0xDA);
#if (BSP_OLED_HEIGHT == 32)
    oled_write_cmd(0x02);
#elif (BSP_OLED_HEIGHT == 64)
    oled_write_cmd(0x12);
#elif (BSP_OLED_HEIGHT == 128)
    oled_write_cmd(0x12);
#endif

    // 设置VCOMH电压
    oled_write_cmd(0xDB);
    oled_write_cmd(0x20);

    // 启用DC-DC电荷泵
    oled_write_cmd(0x8D);
    oled_write_cmd(0x14);

    // 打开显示
    bsp_oled_set_display_on(1);

    // 清屏
    bsp_oled_fill(OLED_BLACK);
    bsp_oled_update_screen();

    oled_dev.initialized = 1;
    LOG_I("OLED initialized successfully!");

    return OLED_OK;
}

void bsp_oled_fill(oled_color_t color)
{
    rt_memset(oled_buffer, (color == OLED_WHITE) ? 0xFF : 0x00, BSP_OLED_BUFFER_SIZE);
}

void bsp_oled_update_screen(void)
{
    for (rt_uint8_t i = 0; i < BSP_OLED_HEIGHT / 8; i++)
    {
        oled_write_cmd(0xB0 + i); // 设置页地址
        oled_write_cmd(0x00);     // 设置列低地址
        oled_write_cmd(0x10);     // 设置列高地址
        oled_write_data(&oled_buffer[i * BSP_OLED_WIDTH], BSP_OLED_WIDTH);
    }
}

void bsp_oled_draw_pixel(rt_uint8_t x, rt_uint8_t y, oled_color_t color)
{
    if (x >= BSP_OLED_WIDTH || y >= BSP_OLED_HEIGHT)
    {
        return;
    }

    // 反色处理
    if (oled_dev.inverted)
    {
        color = (oled_color_t)!color;
    }

    if (color == OLED_WHITE)
    {
        oled_buffer[x + (y / 8) * BSP_OLED_WIDTH] |= (1 << (y % 8));
    }
    else
    {
        oled_buffer[x + (y / 8) * BSP_OLED_WIDTH] &= ~(1 << (y % 8));
    }
}

void bsp_oled_set_cursor(rt_uint8_t x, rt_uint8_t y)
{
    oled_dev.current_x = x;
    oled_dev.current_y = y;
}

char bsp_oled_write_char(char ch, oled_font_t font, oled_color_t color)
{
    // 检查字符范围(仅支持ASCII 32~126)
    if (ch < 32 || ch > 126)
    {
        return 0;
    }

    // 检查边界
    if ((oled_dev.current_x + font.width) > BSP_OLED_WIDTH ||
        (oled_dev.current_y + font.height) > BSP_OLED_HEIGHT)
    {
        return 0;
    }

    // 绘制字符
    for (rt_uint8_t i = 0; i < font.height; i++)
    {
        rt_uint16_t line = font.data[(ch - 32) * font.height + i];
        for (rt_uint8_t j = 0; j < font.width; j++)
        {
            if ((line << j) & 0x8000)
            {
                bsp_oled_draw_pixel(oled_dev.current_x + j, oled_dev.current_y + i, color);
            }
            else
            {
                bsp_oled_draw_pixel(oled_dev.current_x + j, oled_dev.current_y + i, (oled_color_t)!color);
            }
        }
    }

    // 更新光标位置
    oled_dev.current_x += font.width;

    return ch;
}

char bsp_oled_write_string(const char *str, oled_font_t font, oled_color_t color)
{
    while (*str)
    {
        if (bsp_oled_write_char(*str, font, color) != *str)
        {
            return *str;
        }
        str++;
    }
    return '\0';
}

void bsp_oled_draw_line(rt_uint8_t x1, rt_uint8_t y1, rt_uint8_t x2, rt_uint8_t y2, oled_color_t color)
{
    rt_int32_t dx = abs(x2 - x1);
    rt_int32_t dy = abs(y2 - y1);
    rt_int32_t sx = (x1 < x2) ? 1 : -1;
    rt_int32_t sy = (y1 < y2) ? 1 : -1;
    rt_int32_t err = dx - dy;
    rt_int32_t e2;

    bsp_oled_draw_pixel(x2, y2, color);

    while ((x1 != x2) || (y1 != y2))
    {
        bsp_oled_draw_pixel(x1, y1, color);
        e2 = 2 * err;

        if (e2 > -dy)
        {
            err -= dy;
            x1 += sx;
        }

        if (e2 < dx)
        {
            err += dx;
            y1 += sy;
        }
    }
}

void bsp_oled_draw_rectangle(rt_uint8_t x1, rt_uint8_t y1, rt_uint8_t x2, rt_uint8_t y2, oled_color_t color)
{
    bsp_oled_draw_line(x1, y1, x2, y1, color);
    bsp_oled_draw_line(x2, y1, x2, y2, color);
    bsp_oled_draw_line(x2, y2, x1, y2, color);
    bsp_oled_draw_line(x1, y2, x1, y1, color);
}

void bsp_oled_set_contrast(rt_uint8_t value)
{
    oled_write_cmd(0x81);
    oled_write_cmd(value);
}

void bsp_oled_set_display_on(rt_uint8_t on)
{
    if (on)
    {
        oled_write_cmd(0xAF);
        oled_dev.display_on = 1;
    }
    else
    {
        oled_write_cmd(0xAE);
        oled_dev.display_on = 0;
    }
}

rt_uint8_t bsp_oled_get_display_on(void)
{
    return oled_dev.display_on;
}