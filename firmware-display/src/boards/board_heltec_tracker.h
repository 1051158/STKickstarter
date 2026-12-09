#pragma once
/*
 * Heltec Wireless Tracker V1.1 (PCB "HTIT-Tracker V1.2", ESP32-S3FN8,
 * SX1262 LoRa, UC6580 GNSS)  <->  ZJY180-TV2.0 (1.8" ST7735 + XPT2046)
 *
 * The LoRa firmware uses GPIO 5/6 for the ADXL345 tilt sensor (I2C), so the
 * touch screen takes over the lines of the built-in 0.96" TFT instead
 * (GPIO 38-42 are also on header J3). board_init() holds the built-in TFT in
 * reset (GPIO 39 LOW) and its backlight off, so it ignores this traffic.
 *
 *   module pin   GPIO   header
 *   CLK          41     J3
 *   MOSI         42     J3
 *   MISO         44     J3   (UART0 RX pad; Serial runs over native USB)
 *   CS1  (TFT)   38     J3
 *   DC           40     J3
 *   RES           7     J3
 *   BLK          37     J2
 *   CS2  (touch)  4     J3
 *   PEN          17     J3
 *   VCC 3V3, GND
 *
 * Still free: 26, 43. Used by the LoRa firmware: 5/6 (tilt), 8-14 (radio),
 * 33-36 (GNSS), 3 (Vext), 18 (LED), 0 (USER button).
 */
#define BOARD_NAME "Heltec Wireless Tracker"

// ---- shared SPI bus (display + touch) ----
#define PIN_TFT_CLK   41
#define PIN_TFT_MOSI  42
#define PIN_TFT_MISO  44

// ---- display (ST7735) ----
#define PIN_TFT_CS    38   // module "CS1" (was the built-in TFT's CS)
#define PIN_TFT_DC    40   // module "DC"
#define PIN_TFT_RST   7    // module "RES"
#define PIN_TFT_BL    37   // module "BLK" (PWM brightness)

// ---- touch (XPT2046) ----
#define PIN_TOUCH_CS  4    // module "CS2"
#define PIN_TOUCH_IRQ 17   // module "PEN"

#define TFT_SPI_HOST  SPI3_HOST   // LoRa keeps SPI2 (FSPI)

// ---- board ----
#define PIN_BUTTON    0    // USER: hold 3 s = phone pairing, hold 10 s = reset the screen settings

#define PIN_VEXT_CTRL      3    // HIGH = power for GNSS + built-in TFT (V1.1)
#define PIN_BUILTIN_TFT_RST 39  // held LOW: built-in TFT stays in reset
#define PIN_BUILTIN_TFT_BL  21  // held LOW: and dark
