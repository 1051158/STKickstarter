/*
 * Heading from a magnetometer - placeholder until the sensor is chosen.
 *
 * To add one (for example QMC5883L, HMC5883L, LIS3MDL or LIS2MDL):
 *   1. heading_begin(): look for it on I2C (Wire, already started on 5/6),
 *      configure it, set `present = true`.
 *   2. heading_loop(): every ~50 ms read x/y/z, subtract the hard-iron offset
 *      (calibration: turn the board slowly in all directions once and keep
 *      min/max per axis), then
 *         deg = atan2(y, x) * 180 / PI   (+ declination, ~+2 degrees in NL)
 *      If the board is not held flat, tilt-compensate with the ADXL345.
 *      Smooth it (low-pass on sin/cos, not on the angle) and store in `heading`.
 *   3. Mind the mounting: the angle must be for the TOP of the screen.
 * heading_get() then returns true and the Kompas turns with you.
 */
#include <Arduino.h>
#include "heading.h"

static bool present = false;
static float heading = 0;

bool heading_begin() {
  present = false;   // no magnetometer yet
  return present;
}

void heading_loop() {
  if (!present) return;
  // read the sensor here and update `heading`
}

bool heading_get(float *deg) {
  if (!present) return false;
  *deg = heading;
  return true;
}
