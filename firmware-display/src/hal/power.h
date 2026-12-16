#pragma once
/*
 * Power manager: screen state machine, CPU clock, light sleep, battery,
 * GNSS/VEXT gating and the "PWR ..." serial commands.
 *
 *   ACTIVE --(dim_ms idle)--> DIM --(sleep_ms idle)--> SLEEP
 *      ^                                                  |
 *      +----- power_note_activity() (touch, USER button, -+
 *             message, find-me, setup, UI)
 *
 * Modes (PWR MODE perf|balanced|ultra, stored in NVS):
 *   perf      CPU 240 MHz, dim 60 s, sleep 300 s, GNSS always, no light sleep
 *   balanced  CPU 160 (240 while touched) / 80 MHz dim+sleep, dim 20 s,
 *             sleep 40 s, GNSS always   (default)
 *   ultra     CPU 80 (160 while touched), dim 10 s, sleep 20 s, GNSS duty
 *             cycled while the screen sleeps, light sleep on battery,
 *             built-in 0.96" screen off
 *
 * Threading: everything runs in loop()'s task except power_wake_from_isr().
 *
 * Contract for hal/display.cpp (display-eng):
 *  - Poll power_state() each loop: ACTIVE = user brightness, DIM =
 *    min(user, power_dim_brightness()), SLEEP = BL 0 + panel SLPIN.
 *  - pen_isr falling edge: call power_wake_from_isr() (ends power_idle early).
 *  - While power_is_sleeping(): call power_note_activity(PowerWake::TOUCH)
 *    BEFORE any SPI access (touch read, flush, tft.wakeup()). It returns only
 *    after VEXT is back on and the shared SPI pins (CLK 41, MOSI 42, DC 40)
 *    are routed back to SPI3 (power parks them LOW while VEXT is off, so the
 *    unpowered built-in TFT is not phantom-powered through its ESD diodes).
 *  - Never touch the built-in panel while !power_builtin_enabled(); when
 *    power_vext_epoch() differs from the epoch of the last builtin.init(),
 *    run init() again (VEXT was cut: the panel lost its registers).
 *  - Implement display_prepare_light_sleep()/display_resume_from_light_sleep()
 *    (declared in display.h, see the notes there); power.cpp calls them.
 */
#include <stdint.h>
#include <stdbool.h>

enum class PowerState : uint8_t { ACTIVE = 0, DIM = 1, SLEEP = 2 };
enum class PowerMode  : uint8_t { PERF = 0, BALANCED = 1, ULTRA = 2 };
enum class GpsPolicy  : uint8_t { ALWAYS = 0, DUTY = 1, OFF = 2 };

/* What woke us / kept us awake. SERIAL_IO does not light the screen: it only
 * keeps the CPU out of light sleep for a few seconds (the Mac app talks). */
enum class PowerWake : uint8_t { TOUCH, BUTTON, MESSAGE, FINDME, SETUP, UI, SERIAL_IO, BOOT };

/* Wake locks: while any bit is held the screen never leaves ACTIVE. */
enum : uint8_t {
  POWER_HOLD_SETUP      = 1 << 0,   // core: Bluetooth setup window open
  POWER_HOLD_FINDME     = 1 << 1,   // core: someone is looking for you
  POWER_HOLD_TOUCH_DIAG = 1 << 2,   // display: TOUCH RAW/JITTER/CAL running
  POWER_HOLD_UI         = 1 << 3,   // ui: optional (e.g. keyboard open)
  POWER_HOLD_NOSCREEN   = 1 << 4,   // env without touch screen (BUILTIN_SCREEN)
};

void power_begin();                      // setup(): right after board_init(), before core_begin()
void power_loop();                       // first thing in every loop()

/* End of loop(): replaces delay(). ACTIVE/DIM: waits min(max_ms, 2) ms as
 * before. SLEEP: waits up to max_ms (capped per mode) on a task notification
 * (power_wake_from_isr() ends it at once), or light-sleeps when that is safe
 * (battery only, GNSS off, radio idle, display_prepare_light_sleep() ok). */
void     power_idle(uint32_t max_ms);
uint32_t power_idle_last_us();           // time the last power_idle() took
bool     power_idle_last_slept();        // it was a light sleep: leave it out of gap/latency stats

void power_note_activity(PowerWake src); // resets the idle timer; wakes DIM/SLEEP synchronously
void power_wake_from_isr();              // IRAM, ISR-safe: ends power_idle()'s wait early
void power_wake();                       // same, from another task (radio task)
void power_hold(uint8_t bits, bool on);

PowerState power_state();
bool       power_is_sleeping();          // state == SLEEP
PowerMode  power_mode();
GpsPolicy  power_gps_policy();
uint8_t    power_dim_brightness();       // backlight level for DIM (0..255)

/* Built-in 0.96" status screen: false when switched off (PWR BUILTIN off,
 * ultra mode), while the system sleeps, or while VEXT is off. */
bool     power_builtin_enabled();
bool     power_vext_on();
uint32_t power_vext_epoch();             // +1 every time VEXT comes back on

/* Battery (Heltec Wireless Tracker V1.1: VBAT divider on GPIO 1, enabled by GPIO 2). */
uint16_t power_vbat_mv();                // smoothed, 0 = unknown / no divider
int8_t   power_vbat_pct();               // 0..100, -1 = unknown
bool     power_on_usb();                 // a USB host is connected (data, not just a charger)
bool     power_low_battery();            // <= 15 % and not on USB

bool power_serial_cmd(const char *line); // "PWR ..." (PWR HELP lists them). true = handled

/* ---- for core_lora.cpp (GNSS duty cycling) ---- */
bool power_vext_can_gate();              // VEXT may be cut now: built-in off, screen asleep, wiring allows
bool power_vext_set(bool on);            // false = refused (cannot gate on this wiring / screen awake)
