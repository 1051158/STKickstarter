
/*
 * SH KickStarter - prototype firmware: LoRa buddy finder + touch screen
 *
 * Screen : 1.8" 128x160 TFT with resistive touch (ZJY180-TV2.0: ST7735 + XPT2046)
 * Boards : Heltec Wireless Tracker (everything: LoRa, GPS, Bluetooth setup)
 *          ESP32 DevKit (screen only, with pretend LoRa data - for UI work)
 * Design : Figma page "High fi display" (rectangular frames)
 *
 * Layers:
 *   boards/  pins + power-up per board
 *   hal/     display + touch driver, LVGL glue, touch calibration
 *   core/    the LoRa firmware (radio, encryption, groups, GPS, find-me,
 *            Bluetooth setup for the phone app, serial protocol for the Mac app)
 *   app/     settings the screens use (on top of core/)
 *   ui/      theme, navigation, keyboard, screens
 *
 * Serial (115200, USB) speaks the same protocol as before, so the Mac app
 * keeps working. Debug lines from the screen side start with "# ".
 */
#include <Arduino.h>
#include <lvgl.h>
#include "boards/board.h"
#include "hal/display.h"
#include "hal/heading.h"
#include "core/core.h"
#include "app/settings.h"
#include "ui/ui.h"
#include "hal/builtin_screen.h"
#include "hal/builtin_status.h"

static constexpr uint32_t SETUP_HOLD_MS = 3000;    // phone pairing (the core does this on the Tracker)
static constexpr uint32_t RESET_HOLD_MS = 10000;   // screen settings + touch calibration

static uint32_t tick_cb() { return millis(); }

/* USER/BOOT button. Hold 10 s: forget colour and the touch
 * calibration, then restart. Name, group, presets and the radio's frame
 * counter stay (the counter must never go back, or other boards drop our
 * messages as replays). */
static void check_button() {
  static uint32_t down_since = 0;
  static bool setup_sent = false;
  if (digitalRead(PIN_BUTTON) != LOW) {
    down_since = 0;
    setup_sent = false;
    return;
  }
  if (!down_since) down_since = millis() | 1;
#ifndef BOARD_HELTEC_TRACKER
  if (!setup_sent && millis() - down_since > SETUP_HOLD_MS) {
    setup_sent = true;
    core_setup_start();
  }
#endif
  if (millis() - down_since > RESET_HOLD_MS) {
    Serial.println("# main: reset -> touch calibration + colour");
    settings_reset();
    display_forget_calibration();
    delay(100);
    ESP.restart();
  }
}

#ifdef DISPLAY_TEST
/* env heltec_tracker_display_test: only the screen. Colours change every
 * 1.5 s; tapping draws a yellow dot and prints the raw touch values. */
void setup() {
  Serial.begin(115200);
  delay(1500);
  board_init();
  display_test_begin();
}
void loop() { display_test_loop(); }
#else
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);   // USB: never wait for a computer that isn't listening
#endif
  delay(300);
  board_init();

#ifdef BUILTIN_SCREEN
  core_begin();
  builtin_screen_begin();
  return;
#endif
  lv_init();
  lv_tick_set_cb(tick_cb);
  display_init();      // runs touch calibration on first boot
  display_builtin_step("1 scherm ok, radio+gps...");

  core_begin();        // radio, GPS, Bluetooth, stored group/name/presets
  display_builtin_step("2 radio+gps ok");
  heading_begin();     // magnetometer, if there is one (after core: it shares the I2C bus)
  display_builtin_step("3 status...");
  builtin_status_begin();   // GPS status on the built-in 0.96" screen (Tracker)
  display_builtin_step("4 app...");
  settings_load();     // after the core: the name lives there
  Serial.printf("# main: %s, user '%s'\n", BOARD_NAME, userName.c_str());
  ui_init();
  display_builtin_step("5 klaar");
}

void loop() {
  check_button();
  core_loop();
#ifdef BUILTIN_SCREEN
  builtin_screen_loop();
  delay(5);
  return;
#endif
  heading_loop();
  const uint32_t idle_ms = lv_timer_handler();
  builtin_status_loop();
  display_loop();
  delay(idle_ms > 5 ? 5 : (idle_ms == 0 ? 1 : idle_ms));
}
#endif  // DISPLAY_TEST
