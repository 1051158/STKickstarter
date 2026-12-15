#pragma once
/*
 * Heading: which way the top of the screen points, in degrees from north
 * (0 = north, 90 = east). Used by the Kompas so the dots point the right way
 * while you stand still.
 *
 * Without a magnetometer heading_get() returns false, and the Kompas does
 * what it does now: GPS course while walking, north-up while standing.
 *
 * Adding the magnetometer later = filling in heading.cpp only. Nothing else
 * has to change: the Kompas already asks heading_get() first.
 *
 * Wiring: put it on the same I2C bus as the ADXL345 tilt sensor
 * (SDA GPIO 5, SCL GPIO 6, 3V3, GND). The LoRa core already starts that bus
 * (Wire.begin(5, 6)) in core_begin(), so heading_begin() must run after it.
 */
#include <stdbool.h>

bool heading_begin();            // after core_begin(); true if a magnetometer answered
void heading_loop();             // every loop(): read + smooth (standby when inactive/asleep)
void heading_set_active(bool on);// true while Kompas is visible (or heading is needed); false -> hw standby
bool heading_get(float *deg);    // true + degrees 0..360 when the heading is reliable
int  heading_state();            // 0 no magnetometer, 1 not calibrated yet (turn it round), 2 ok
