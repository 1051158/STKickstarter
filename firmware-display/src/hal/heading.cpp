/*
 * Heading from a GY-271 magnetometer on the I2C bus (SDA 5, SCL 6, the bus the
 * LoRa core already starts for the ADXL345). Optional: without a sensor, or
 * before it is calibrated, heading_get() returns false and the Kompas works
 * as before (GPS course while walking, north-up when standing still).
 *
 * Chips found automatically (GY-271 boards come with any of them):
 *   QMC5883L at 0x0D, QMC5883P at 0x2C, HMC5883L at 0x1E
 *
 * Calibration happens by itself: the lowest and highest reading per axis are
 * kept (hard-iron offset). Turn the board slowly once all the way round, flat,
 * and the heading becomes valid. Saved, so once is enough.
 *
 * Serial commands (Serial Monitor):
 *   MAG          sensor, raw values, calibration and heading
 *   MAG NORTH    hold the TOP of the screen to the north, then send: sets the offset
 *   MAG FLIP     turning the board clockwise makes the heading go down? send this
 *   MAG RESET    forget the calibration (turn it round again afterwards)
 */
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <math.h>
#include "heading.h"
#include "display.h"
#include "power.h"

__attribute__((weak)) bool loop_serial_cmd(const char *) { return false; }

#define DECLINATION 2.5f   // magnetic north is ~2.5 degrees east of true north in the Netherlands

enum Chip : uint8_t { NONE, QMC5883L, QMC5883P, HMC5883L };
static Chip chip = NONE;
static uint8_t addr = 0;
static int32_t span_needed = 1000;   // calibrated when x and y have moved this much

static int16_t raw[3];
static int16_t lo[3] = {32767, 32767, 32767}, hi[3] = {-32768, -32768, -32768};
static float offset_deg = 0;   // MAG NORTH
static bool flip = false;      // MAG FLIP
static float sx = 0, sy = 1;   // smoothed sin/cos of the heading
static float heading = 0;
static bool have_heading = false;
static uint32_t saved_at = 0;
static bool dirty = false;
static bool mag_wanted = true;      // UI notifies whether Kompas is visible
static bool mag_sleeping = false;   // sensor currently in hardware standby/suspend

static bool write_reg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static bool read_regs(uint8_t a, uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(a);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(a, n) != n) return false;
  return Wire.readBytes(buf, n) == n;
}

static const char *chip_name() {
  switch (chip) {
    case QMC5883L: return "QMC5883L";
    case QMC5883P: return "QMC5883P";
    case HMC5883L: return "HMC5883L";
    default:       return "none";
  }
}

static void load() {
  Preferences p;
  p.begin("heading", true);
  if (p.getBytesLength("lo") == sizeof(lo) && p.getBytesLength("hi") == sizeof(hi) && p.getUChar("chip", 0) == chip) {
    p.getBytes("lo", lo, sizeof(lo));
    p.getBytes("hi", hi, sizeof(hi));
  }
  offset_deg = p.getFloat("offset", 0);
  flip = p.getBool("flip", false);
  p.end();
}

static void save() {
  Preferences p;
  p.begin("heading", false);
  p.putBytes("lo", lo, sizeof(lo));
  p.putBytes("hi", hi, sizeof(hi));
  p.putUChar("chip", chip);
  p.putFloat("offset", offset_deg);
  p.putBool("flip", flip);
  p.end();
  saved_at = millis();
  dirty = false;
}

static void mag_apply_power(bool sleep) {
  if (chip == NONE) return;
  switch (chip) {
    case QMC5883L:
      // Active: OSR=128 (0x80), +-2G (0x00), 50 Hz (0x04), Continuous (0x01) = 0x85 (~0.25 mA vs ~2.5 mA at 200 Hz)
      // Standby: 0x00 (~3 uA)
      if (!sleep) write_reg(0x0B, 0x01);
      write_reg(0x09, sleep ? 0x00 : 0x85);
      break;
    case QMC5883P:
      // Active: OSR2=8 (0xC0), OSR1=8 (0x00), 50 Hz (0x04), Normal (0x01) = 0xC5
      // Suspend: 0x00 (~2 uA)
      write_reg(0x0A, sleep ? 0x00 : 0xC5);
      break;
    case HMC5883L:
      // Active: Continuous (0x00, 15 Hz configured in reg 0x00=0x70); Idle: 0x02 (~2 uA)
      write_reg(0x02, sleep ? 0x02 : 0x00);
      break;
    default:
      break;
  }
  mag_sleeping = sleep;
}

bool heading_begin() {
  uint8_t b[3];
  // QMC5883L: chip ID register 0x0D reads 0xFF
  if (read_regs(0x0D, 0x0D, b, 1) && b[0] == 0xFF) {
    chip = QMC5883L;
    addr = 0x0D;
    write_reg(0x0B, 0x01);   // SET/RESET period
    write_reg(0x09, 0x85);   // continuous, 50 Hz, +-2 G, oversampling 128
    span_needed = 1000;      // 12000 per gauss; NL horizontal field ~0.19 G
  } else if (read_regs(0x2C, 0x00, b, 1) && b[0] == 0x80) {   // QMC5883P: chip ID 0x80
    chip = QMC5883P;
    addr = 0x2C;
    write_reg(0x29, 0x06);   // axis signs
    write_reg(0x0B, 0x08);   // set/reset on, +-8 G
    write_reg(0x0A, 0xC5);   // normal, 50 Hz
    span_needed = 500;
  } else if (read_regs(0x1E, 0x0A, b, 3) && b[0] == 'H' && b[1] == '4' && b[2] == '3') {   // HMC5883L
    chip = HMC5883L;
    addr = 0x1E;
    write_reg(0x00, 0x70);   // 8 samples averaged, 15 Hz
    write_reg(0x01, 0x20);   // +-1.3 G, 1090 per gauss
    write_reg(0x02, 0x00);   // continuous
    span_needed = 150;
  } else {
    chip = NONE;
    Serial.println("# heading: no magnetometer found (fine: the Kompas works without)");
    return false;
  }
  mag_sleeping = false;
  load();
  Serial.printf("# heading: %s at 0x%02X, %s\n", chip_name(), addr,
                hi[0] - lo[0] >= span_needed ? "calibrated" : "turn the board round once to calibrate");
  return true;
}

static bool read_raw() {
  uint8_t b[6];
  switch (chip) {
    case QMC5883L:   // X, Y, Z, little endian, from 0x00
      if (!read_regs(addr, 0x00, b, 6)) return false;
      raw[0] = (int16_t)(b[0] | b[1] << 8);
      raw[1] = (int16_t)(b[2] | b[3] << 8);
      raw[2] = (int16_t)(b[4] | b[5] << 8);
      return true;
    case QMC5883P:   // X, Y, Z, little endian, from 0x01
      if (!read_regs(addr, 0x01, b, 6)) return false;
      raw[0] = (int16_t)(b[0] | b[1] << 8);
      raw[1] = (int16_t)(b[2] | b[3] << 8);
      raw[2] = (int16_t)(b[4] | b[5] << 8);
      return true;
    case HMC5883L:   // X, Z, Y, big endian, from 0x03
      if (!read_regs(addr, 0x03, b, 6)) return false;
      raw[0] = (int16_t)(b[0] << 8 | b[1]);
      raw[2] = (int16_t)(b[2] << 8 | b[3]);
      raw[1] = (int16_t)(b[4] << 8 | b[5]);
      return true;
    default:
      return false;
  }
}

static bool calibrated() { return hi[0] - lo[0] >= span_needed && hi[1] - lo[1] >= span_needed; }

void heading_set_active(bool on) { mag_wanted = on; }

void heading_loop() {
  if (chip == NONE) return;
  static uint32_t next_at = 0;

  // Keep sensor active when Kompas is visible (or built-in status screen shows heading)
  // and the device is awake; otherwise put the chip into ~2-3 uA hardware standby.
  const bool want_on = !power_is_sleeping() && (mag_wanted || power_builtin_enabled());
  if (!want_on) {
    if (!mag_sleeping) mag_apply_power(true);
    return;
  }
  if (mag_sleeping) {
    mag_apply_power(false);
    next_at = millis() + 25;   // allow one 50 Hz conversion to settle after wakeup
    return;
  }

  if ((int32_t)(millis() - next_at) < 0) return;
  next_at = millis() + 50;   // 20 times a second
  if (!read_raw()) return;
  if (raw[0] == -4096 || raw[1] == -4096) return;   // HMC5883L overflow

  // calibration: keep the extremes (ignoring single wild readings is left to the smoothing)
  for (int i = 0; i < 3; i++) {
    if (raw[i] < lo[i]) { lo[i] = raw[i]; dirty = true; }
    if (raw[i] > hi[i]) { hi[i] = raw[i]; dirty = true; }
  }
  const uint32_t save_age = millis() - saved_at;
  if (dirty && calibrated() &&
      ((save_age > 30000 && !display_touch_busy()) || save_age > 300000))
    save();
  if (!calibrated()) {
    have_heading = false;
    return;
  }

  // centre each axis, scale to the same size (soft-iron, roughly), then the angle
  const float x = (raw[0] - (lo[0] + hi[0]) / 2.0f) / ((hi[0] - lo[0]) / 2.0f);
  const float y = (raw[1] - (lo[1] + hi[1]) / 2.0f) / ((hi[1] - lo[1]) / 2.0f);
  float deg = atan2f(y, x) * 180.0f / (float)M_PI;
  if (flip) deg = -deg;
  deg += offset_deg + DECLINATION;

  // smooth on sin/cos, so 359 -> 1 degrees doesn't swing through 180
  const float r = deg * (float)M_PI / 180.0f;
  sx += 0.25f * (sinf(r) - sx);
  sy += 0.25f * (cosf(r) - sy);
  heading = atan2f(sx, sy) * 180.0f / (float)M_PI;
  if (heading < 0) heading += 360;
  have_heading = true;
}

bool heading_get(float *deg) {
  if (!have_heading) return false;
  *deg = heading;
  return true;
}

int heading_state() { return chip == NONE ? 0 : have_heading ? 2 : 1; }

/* "MAG ..." commands; the LoRa core passes on what it doesn't know, and
 * anything not starting with MAG is forwarded to power/touch/loop diagnostics. */
bool core_serial_extra(const char *line) {
  if (strncmp(line, "MAG", 3) != 0) {
    return power_serial_cmd(line) || display_serial_cmd(line) || loop_serial_cmd(line);
  }
  const char *arg = line + 3;
  while (*arg == ' ') arg++;
  if (chip == NONE && heading_begin() == false) {
    Serial.println("MAG none (check SDA 5, SCL 6, 3V3, GND)");
    return true;
  }
  if (!strcmp(arg, "NORTH")) {
    if (!have_heading) {
      Serial.println("ERR turn the board round once first (not calibrated yet)");
      return true;
    }
    offset_deg -= heading;   // the current direction becomes 0 = north
    while (offset_deg < -180) offset_deg += 360;
    while (offset_deg > 180) offset_deg -= 360;
    save();
    Serial.printf("MAG north set, offset %.1f\n", offset_deg);
  } else if (!strcmp(arg, "FLIP")) {
    flip = !flip;
    save();
    Serial.printf("MAG flip %s\n", flip ? "on" : "off");
  } else if (!strcmp(arg, "RESET")) {
    for (int i = 0; i < 3; i++) { lo[i] = 32767; hi[i] = -32768; }
    have_heading = false;
    save();
    Serial.println("MAG calibration forgotten: turn the board slowly round once");
  } else {
    Serial.printf("MAG %s raw %d %d %d span %d %d (need %ld) %s%s", chip_name(), raw[0], raw[1], raw[2],
                  hi[0] - lo[0], hi[1] - lo[1], (long)span_needed, calibrated() ? "calibrated" : "NOT calibrated",
                  mag_sleeping ? " [standby]" : "");
    if (have_heading) Serial.printf(" heading %.0f", heading);
    Serial.println();
  }
  return true;
}
