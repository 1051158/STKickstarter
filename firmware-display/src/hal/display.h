#pragma once
/*
 * Display + touch (ZJY180-TV2.0: ST7735 + XPT2046) for LVGL.
 */
#include <lvgl.h>

#define DISPLAY_W 128
#define DISPLAY_H 160

/* Starts the panel, runs the touch calibration on first boot (stored in
 * flash), and registers the LVGL display and touch input. */
void display_init();

/* 0..255 */
void display_set_brightness(uint8_t level);

/* Forget the stored touch calibration (asked again on next boot). */
void display_forget_calibration();

/* Every loop(): syncs display/built-in power state (dim/sleep/wake), runs
 * pending touch calibration, and releases the SPI bus once DMA finishes. */
void display_loop();

/* Call at the top of loop() before power_loop(): handles PEN wake interrupts
 * and ensures power_note_activity() runs before any SPI access. */
void display_poll_wake();

/* true while the 1.8" panel is in hardware sleep (SLPIN + backlight off). */
bool display_is_asleep();

/* Light-sleep handoff (called only in PowerState::SLEEP by hal/power.cpp).
 * prepare() flushes DMA, verifies CS high & BL off, disables PEN edge ISR and
 * arms PEN low-level wakeup; returns false if a touch/transfer is active.
 * resume() disarms wakeup and restores PEN edge ISR; returns true (and arms
 * wake-tap swallow) if PEN is currently LOW. Does not call power_note_activity(). */
bool display_prepare_light_sleep();
bool display_resume_from_light_sleep();

/* A start-up step on Serial and on the built-in screen (Tracker). */
void display_builtin_step(const char *text);

/* Finish the screen transfer that may still be running (DMA) and let go of the
 * shared SPI bus. Call before anything else uses that bus (built-in screen). */
void display_flush_sync();

/* true while the touch screen is pressed or was touched less than 1.5 s ago:
 * a good moment to postpone slow work (flash writes, built-in screen redraws). */
bool display_touch_busy();

/* "TOUCH ..." serial commands (TOUCH HELP lists them). true = handled. */
bool display_serial_cmd(const char *line);

/* Screen transfers (LVGL flushes) since the last call: count, average and
 * longest time spent in the flush callback, in microseconds. Resets the counters. */
void display_flush_stats(uint32_t *count, uint32_t *avg_us, uint32_t *max_us);

/* Screen test without LVGL (env heltec_tracker_display_test). */
void display_test_begin();
void display_test_loop();
