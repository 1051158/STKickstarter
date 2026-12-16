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

/* Every loop(): runs the touch calibration once it was asked for, and lets go
 * of the SPI bus once the last screen transfer has finished. */
void display_loop();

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
