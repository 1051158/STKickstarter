#pragma once
/*
 * GPS status on the Tracker's built-in 0.96" screen, next to the touch
 * screen (same content as env heltec_tracker_builtin): fix + satellites,
 * HDOP, board ID + group, nearest friend + distance. Updated once a second.
 * Needs BUILTIN_STATUS (boards/board_heltec_tracker.h): touch screen CS1 on
 * GPIO 26. Does nothing on other boards.
 */
void builtin_status_begin();       // after display_init() and core_begin()
void builtin_status_loop();        // every loop(), after lv_timer_handler()
void builtin_status_invalidate();  // force next draw (e.g. after wake or VEXT restore)
