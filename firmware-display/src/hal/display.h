#pragma once
/*
 * Display + touch hardware layer (ZJY180-TV2.0: ST7735 128x160 + XPT2046).
 * Pins come from boards/board.h, so this file is the same for every board.
 */
#include <lvgl.h>

#define DISPLAY_W 128
#define DISPLAY_H 160

/* Starts the panel, runs the touch calibration on first boot (stored in
 * flash), and registers the LVGL display + touch input. Call after lv_init(). */
void display_init();

/* 0..255 */
void display_set_brightness(uint8_t level);

/* Forget the stored touch calibration (asked again on next boot). */
void display_forget_calibration();

/* Every loop(): runs the touch calibration once the first tap asked for it. */
void display_loop();

/* A start-up step on Serial and on the built-in screen (Tracker). */
void display_builtin_step(const char *text);

/* Wait for any in-flight SPI DMA transfer to complete before sharing the SPI bus. */
void display_flush_sync();

/* Screen test without LVGL (env heltec_tracker_display_test). */
void display_test_begin();
void display_test_loop();
