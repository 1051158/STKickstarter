#pragma once
/*
 * ESP32 DevKit (ESP32-WROOM-32)  <->  ZJY180-TV2.0 (1.8" ST7735 + XPT2046)
 *
 * Display and touch share one SPI bus (VSPI) with their own chip-select.
 */
#define BOARD_NAME "ESP32 DevKit"

// ---- shared SPI bus ----
#define PIN_TFT_CLK   18   // module "CLK"
#define PIN_TFT_MOSI  23   // module "MOSI"
#define PIN_TFT_MISO  19   // module "MISO" (touch only)

// ---- display (ST7735) ----
#define PIN_TFT_CS    5    // module "CS1"
#define PIN_TFT_DC   27    // module "DC"
#define PIN_TFT_RST  33    // module "RES"
#define PIN_TFT_BL   32    // module "BLK" (PWM brightness)

// ---- touch (XPT2046) ----
#define PIN_TOUCH_CS  21   // module "CS2"
#define PIN_TOUCH_IRQ 22   // module "PEN" (low while touched)

#define TFT_SPI_HOST  SPI3_HOST   // VSPI

// ---- board ----
#define PIN_BUTTON    0    // BOOT: hold 3 s = (pretend) phone pairing, hold 10 s = reset the screen settings

// ---- power (hal/power) ----
#define POWER_HAS_VBAT      0   // no battery divider on a DevKit
#define POWER_CAN_GATE_VEXT 0   // no switched rail
