#pragma once
/*
 * Heltec Wireless Tracker V1.1 (PCB "HTIT-Tracker V1.2", ESP32-S3FN8,
 * SX1262 LoRa, UC6580 GNSS)  <->  ZJY180-TV2.0 (1.8" ST7735 + XPT2046)
 *
 * The LoRa firmware uses GPIO 5/6 for the ADXL345 tilt sensor (I2C), so the
 * touch screen shares the SPI lines of the built-in 0.96" TFT (GPIO 41/42 and
 * DC 40, also on header J3). Each screen has its own chip-select, so both
 * work: the touch screen shows the app, the built-in one the GPS status
 * (hal/builtin_status). BUILTIN_STATUS 0 = old wiring (CS1 on 38, built-in
 * screen kept in reset and dark).
 *
 *   module pin   GPIO   header
 *   CLK          41     J3   (optional 33-47 ohm series resistor if wires > 10 cm)
 *   MOSI         42     J3   (optional 33-47 ohm series resistor if wires > 10 cm)
 *   MISO         44     J3   (UART0 RX pad; Serial runs over native USB — never call Serial0.begin() on default pins)
 *   CS1  (TFT)   26     J3   (38 with BUILTIN_STATUS 0; safe on S3FN8 without PSRAM, DO NOT use GPIO 26 on PSRAM S3 variants)
 *   DC           40     J3
 *   RES           7     J3
 *   BLK          37     J2
 *   CS2  (touch)  4     J3
 *   PEN          17     J3   (open-drain PENIRQ: internal pull-up enabled in firmware; 10 kOhm to 3V3 recommended on hardware)
 *   VCC 3V3, GND             (add 10 uF + 100 nF decoupling at module VCC/GND; close J1 if module has a 662K LDO)
 *
 * Still free: 43. Used by the LoRa firmware: 5/6 (tilt), 8-14 (radio),
 * 33-36 (GNSS), 3 (Vext), 18 (LED), 0 (USER button), 1/2 (battery voltage).
 */
#define BOARD_NAME "Heltec Wireless Tracker"

// ---- shared SPI bus (display + touch) ----
#define PIN_TFT_CLK   41
#define PIN_TFT_MOSI  42
#define PIN_TFT_MISO  44

// Built-in 0.96" screen as GPS status screen next to the touch screen.
// Off for env heltec_tracker_builtin (no touch screen, Adafruit driver).
#ifndef BUILTIN_STATUS
#ifdef BUILTIN_SCREEN
#define BUILTIN_STATUS 0
#else
#define BUILTIN_STATUS 1
#endif
#endif

// ---- display (ST7735) ----
#if BUILTIN_STATUS
#define PIN_TFT_CS    26   // module "CS1" (38 belongs to the built-in screen)
#else
#define PIN_TFT_CS    38   // module "CS1" (the built-in screen stays in reset)
#endif
#define PIN_TFT_DC    40   // module "DC"
#define PIN_TFT_RST   7    // module "RES"
#define PIN_TFT_BL    37   // module "BLK" (PWM brightness)

// ---- touch (XPT2046) ----
#define PIN_TOUCH_CS  4    // module "CS2"
#define PIN_TOUCH_IRQ 17   // module "PEN"

#define TFT_SPI_HOST  SPI3_HOST   // LoRa keeps SPI2 (FSPI)

// ---- board ----
#define PIN_BUTTON    0    // USER: hold 3 s = phone pairing, hold 10 s = reset the screen settings

#define PIN_VEXT_CTRL      3    // HIGH = power for GNSS + GNSS LNA + built-in TFT (V1.1)
#define PIN_BUILTIN_TFT_CS  38  // built-in 0.96" TFT (shares CLK 41, MOSI 42, DC 40)
#define PIN_BUILTIN_TFT_RST 39
#define PIN_BUILTIN_TFT_BL  21

// ---- power (hal/power) ----
// Battery: VBAT -> 390k/100k divider -> GPIO 1, switched on by GPIO 2 (V1.1 only,
// active HIGH; driven through the internal pull-up like Meshtastic's
// ADC_USE_PULLUP). Factor 4.9 * 1.045 and 2.5 dB attenuation from Meshtastic
// variants/esp32s3/heltec_wireless_tracker/variant.h (calibrated on real boards).
#define POWER_HAS_VBAT     1
#define PIN_VBAT_ADC       1
#define PIN_VBAT_CTRL      2
#define VBAT_DIVIDER       (4.9f * 1.045f)
#define PIN_LORA_DIO1      14   // SX1262 IRQ: light-sleep wake source
#define PIN_LORA_NSS       8
// VEXT may only be cut (GNSS duty cycling) when the built-in TFT has its own
// chip-select: with CS1 on 38 it is the touch screen's CS and would keep
// phantom-powering the unpowered panel through its ESD diodes.
#if BUILTIN_STATUS && !defined(BUILTIN_SCREEN)
#define POWER_CAN_GATE_VEXT 1
#else
#define POWER_CAN_GATE_VEXT 0
#endif
