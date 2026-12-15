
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
#include "hal/power.h"
#include "core/core.h"
#include "app/settings.h"
#include "ui/ui.h"
#include "hal/builtin_screen.h"
#include "hal/builtin_status.h"

static constexpr uint32_t SETUP_HOLD_MS = 3000;    // phone pairing (the core does this on the Tracker)
static constexpr uint32_t RESET_HOLD_MS = 10000;   // screen settings + touch calibration

#ifndef DISPLAY_TEST
struct LoopTiming {
  uint32_t iters = 0;
  uint64_t core_sum = 0, head_sum = 0, lv_sum = 0, status_sum = 0, disp_sum = 0;
  uint32_t core_max = 0, head_max = 0, lv_max = 0, status_max = 0, disp_max = 0;
  uint32_t gap_max = 0, last_iter_us = 0;

  void reset() {
    iters = 0;
    core_sum = head_sum = lv_sum = status_sum = disp_sum = 0;
    core_max = head_max = lv_max = status_max = disp_max = 0;
    gap_max = 0;
    last_iter_us = 0;
  }
};
static LoopTiming loop_stat;

bool loop_serial_cmd(const char *line) {
  if (strcmp(line, "LOOP STAT") != 0) return false;
  const uint32_t n = loop_stat.iters ? loop_stat.iters : 1;
  uint32_t fl_n = 0, fl_avg = 0, fl_max = 0;
  display_flush_stats(&fl_n, &fl_avg, &fl_max);
  uint32_t tx_n = 0, tx_fail = 0, tx_to = 0, toa_last = 0, toa_max = 0;
  uint8_t q_hwm = 0;
  core_radio_stats(&tx_n, &tx_fail, &tx_to, &toa_last, &toa_max, &q_hwm);
  Serial.printf("# loop: %lu iters, max_gap=%lu us\n", (unsigned long)loop_stat.iters,
                (unsigned long)loop_stat.gap_max);
  Serial.printf("#   core_loop      avg=%lu max=%lu us\n", (unsigned long)(loop_stat.core_sum / n),
                (unsigned long)loop_stat.core_max);
  Serial.printf("#   heading_loop   avg=%lu max=%lu us\n", (unsigned long)(loop_stat.head_sum / n),
                (unsigned long)loop_stat.head_max);
  Serial.printf("#   lv_timer       avg=%lu max=%lu us (flush: %lu calls, avg=%lu max=%lu us)\n",
                (unsigned long)(loop_stat.lv_sum / n), (unsigned long)loop_stat.lv_max,
                (unsigned long)fl_n, (unsigned long)fl_avg, (unsigned long)fl_max);
  Serial.printf("#   builtin_status avg=%lu max=%lu us\n", (unsigned long)(loop_stat.status_sum / n),
                (unsigned long)loop_stat.status_max);
  Serial.printf("#   display_loop   avg=%lu max=%lu us\n", (unsigned long)(loop_stat.disp_sum / n),
                (unsigned long)loop_stat.disp_max);
  Serial.printf("#   radio task     tx=%lu fail=%lu timeout=%lu toa_last=%lu toa_max=%lu ms q_hwm=%u\n",
                (unsigned long)tx_n, (unsigned long)tx_fail, (unsigned long)tx_to,
                (unsigned long)toa_last, (unsigned long)toa_max, (unsigned)q_hwm);
  loop_stat.reset();
  return true;
}
#endif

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
  power_note_activity(PowerWake::BUTTON);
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
  delay(20);
  board_init();
  power_begin();

#ifdef BUILTIN_SCREEN
  power_hold(POWER_HOLD_NOSCREEN, true);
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
  static bool prev_was_sleeping = false;
  const uint32_t t0 = micros();
  if (loop_stat.last_iter_us && !power_idle_last_slept() && !prev_was_sleeping) {
    const uint32_t gap = t0 - loop_stat.last_iter_us;
    if (gap > loop_stat.gap_max) loop_stat.gap_max = gap;
  }
  loop_stat.last_iter_us = t0;

#ifndef BUILTIN_SCREEN
  display_poll_wake();   // PEN wake -> power_note_activity() before power_loop() / SPI
#endif
  check_button();
  power_loop();

  const uint32_t t_core0 = micros();
  core_loop();
  const uint32_t dt_core = micros() - t_core0;
#ifdef BUILTIN_SCREEN
  loop_stat.iters++;
  loop_stat.core_sum += dt_core;
  if (dt_core > loop_stat.core_max) loop_stat.core_max = dt_core;
  builtin_screen_loop();
  prev_was_sleeping = power_is_sleeping();
  power_idle(2);
  return;
#endif
  const uint32_t t_head0 = micros();
  heading_loop();
  const uint32_t dt_head = micros() - t_head0;

  // If power just woke while the panel is still in SLPIN, wake the panel before
  // LVGL renders so the fresh frame draws during the ST7735 SLPOUT settle window.
  uint32_t dt_dp = 0;
  bool dp_ran = false;
  if (!power_is_sleeping() && display_is_asleep()) {
    const uint32_t t_dp0 = micros();
    display_loop();
    dt_dp = micros() - t_dp0;
    dp_ran = true;
  }

  uint32_t dt_lv = 0;
  uint32_t idle_ms = 100;
  if (!(power_is_sleeping() && display_is_asleep())) {
    const uint32_t t_lv0 = micros();
    idle_ms = lv_timer_handler();
    dt_lv = micros() - t_lv0;
  }

  const uint32_t t_st0 = micros();
  builtin_status_loop();
  const uint32_t dt_st = micros() - t_st0;

  if (!dp_ran) {
    const uint32_t t_dp0 = micros();
    display_loop();
    dt_dp = micros() - t_dp0;
  }

  loop_stat.iters++;
  loop_stat.core_sum += dt_core;
  if (dt_core > loop_stat.core_max) loop_stat.core_max = dt_core;
  loop_stat.head_sum += dt_head;
  if (dt_head > loop_stat.head_max) loop_stat.head_max = dt_head;
  loop_stat.lv_sum += dt_lv;
  if (dt_lv > loop_stat.lv_max) loop_stat.lv_max = dt_lv;
  loop_stat.status_sum += dt_st;
  if (dt_st > loop_stat.status_max) loop_stat.status_max = dt_st;
  loop_stat.disp_sum += dt_dp;
  if (dt_dp > loop_stat.disp_max) loop_stat.disp_max = dt_dp;

  prev_was_sleeping = power_is_sleeping();
  power_idle(prev_was_sleeping ? 100 : idle_ms);
}
#endif  // DISPLAY_TEST
