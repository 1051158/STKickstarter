#pragma once
/*
 * Board selection. platformio.ini sets one of these per environment:
 *   -D BOARD_ESP32_DEVKIT     (env:esp32dev)
 *   -D BOARD_HELTEC_TRACKER   (env:heltec_tracker)
 *
 * To add another board: copy one of the board_*.h files, change the pins,
 * add a -D flag and an #elif below. Nothing else in the code needs to change.
 */
#if defined(BOARD_ESP32_DEVKIT)
#include "board_esp32_devkit.h"
#elif defined(BOARD_HELTEC_TRACKER)
#include "board_heltec_tracker.h"
#else
#error "No board selected: build with -D BOARD_ESP32_DEVKIT or -D BOARD_HELTEC_TRACKER"
#endif

/* Board-specific power-up (e.g. Vext on the Tracker). Call first in setup(). */
void board_init();
