/**
 * LVGL 9.2 configuration for the SH KickStarter prototype.
 * Only the settings that differ from LVGL's defaults are listed here.
 *
 * Arduino IDE users: copy this file to  <Arduino>/libraries/lv_conf.h
 */
#if 1
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16                     /* ST7735 runs in RGB565 */

#define LV_USE_STDLIB_MALLOC  LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING  LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_USE_OS LV_OS_NONE
#define LV_DEF_REFR_PERIOD 10                 /* only costs time when something changed; press feedback sooner */

#define LV_DRAW_SW_COMPLEX 1
#define LV_DRAW_SW_SHADOW_CACHE_SIZE 8
#define LV_DRAW_SW_CIRCLE_CACHE_SIZE 8

/* Fonts (Figma sizes scaled 393 -> 128 px, never below 8 px).
 * The built-in Montserrat fonts include LVGL's symbol icons. */
#define LV_FONT_MONTSERRAT_8  1
#define LV_FONT_MONTSERRAT_10 1
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_DEFAULT &lv_font_montserrat_10

#define LV_USE_LABEL        1
#define LV_USE_IMAGE        1
#define LV_USE_TEXTAREA     1
#define LV_USE_BUTTONMATRIX 1

#define LV_USE_LOG 0
#define LV_BUILD_EXAMPLES 0

#endif /* LV_CONF_H */
#endif
