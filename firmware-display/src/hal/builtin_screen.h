#pragma once
/*
 * The Tracker's built-in 0.96" 80x160 screen, for a board without the touch
 * screen (env heltec_tracker_builtin). Shows the GPS status and the nearest
 * friend. Both screens use GPIO 38-42, so only one of them can be on.
 */
#ifdef BUILTIN_SCREEN
void builtin_screen_begin();   // after core_begin()
void builtin_screen_loop();    // every loop()
#endif
