/*
 * Copyright (c) 2020, RudyLo <luhuadong@163.com>
 * Copyright (c) 2026, RT-Thread Community
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef __BSP_OLED_FONTS_H__
#define __BSP_OLED_FONTS_H__

#include "bsp_oled.h"

#ifdef __cplusplus
extern "C" {
#endif

/*************************** 字体声明 ***************************/
#ifdef BSP_OLED_INCLUDE_FONT_6x8
extern const oled_font_t Font_6x8;
#endif

#ifdef BSP_OLED_INCLUDE_FONT_7x10
extern const oled_font_t Font_7x10;
#endif

#ifdef BSP_OLED_INCLUDE_FONT_11x18
extern const oled_font_t Font_11x18;
#endif

#ifdef BSP_OLED_INCLUDE_FONT_16x26
extern const oled_font_t Font_16x26;
#endif

#ifdef __cplusplus
}
#endif

#endif // __BSP_OLED_FONTS_H__