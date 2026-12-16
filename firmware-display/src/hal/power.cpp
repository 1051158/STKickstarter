// power.cpp - see hal/power.h.
//
// Current model behind "PWR STAT" (estimates from datasheets, 3.3 V rail ~= battery current through the LDO;
// measure with a USB power meter / PPK2 to replace them):
//   ESP32-S3 (WiFi off, loop mostly idle in WAITI)  240 MHz ~32 mA, 160 MHz ~25 mA, 80 MHz ~19 mA,
//                                                   light sleep ~0.3 mA
//   NimBLE advertising / connected (setup only)     ~+8 mA average; controller off otherwise
//   ZJY180 1.8" TFT: ST7735 logic ~4 mA + backlight ~20 mA at full, SLPIN + BL 0 ~0.05 mA
//   Built-in 0.96" TFT: logic ~2 mA + backlight ~10 mA
//   UC6580 GNSS dual-band tracking incl. LNA ~33 mA, in reset ~10 mA (unmeasured), VEXT off 0
//   SX1262 continuous RX, DC-DC regulator ~4.6 mA; TX 22 dBm ~118 mA * airtime
//   ADXL345 12.5 Hz low-power ~0.03 mA; board (LDO quiescent, leakage) ~1 mA
#include <Arduino.h>
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "boards/board.h"
#include "core/core.h"
#include "hal/display.h"
#include "hal/power.h"
#if POWER_CAN_GATE_VEXT
#include <soc/gpio_struct.h>
#endif
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
#include <soc/usb_serial_jtag_struct.h>
#endif

// display.cpp provides these (display-eng). Weak fallbacks: never light-sleep without them;
// display_is_asleep() defaults true for builds without display.cpp (heltec_tracker_builtin).
__attribute__((weak)) bool display_prepare_light_sleep() { return false; }
__attribute__((weak)) bool display_resume_from_light_sleep() { return false; }
__attribute__((weak)) bool display_is_asleep() { return true; }

namespace {

struct ModeCfg {
  const char *name;
  uint16_t cpu_active, cpu_burst, cpu_idle;   // MHz: ACTIVE, ACTIVE while touched, DIM/SLEEP
  uint32_t dim_ms, sleep_ms;
  uint8_t dim_level;
  GpsPolicy gps;
  bool light_sleep;
  bool builtin;
  uint16_t idle_cap_ms;                        // longest power_idle() wait in SLEEP without light sleep
};

const ModeCfg MODES[] = {
    {"perf", 240, 240, 240, 0, 0, 80, GpsPolicy::ALWAYS, false, false, 20},
    {"balanced", 160, 240, 80, 20000, 40000, 40, GpsPolicy::ALWAYS, true, false, 50},
    {"ultra", 80, 160, 80, 10000, 20000, 25, GpsPolicy::DUTY, true, false, 100},
};

constexpr uint32_t LS_MAX_MS = 2000;          // light sleep at most this long (USB plug-in, battery, motion)
constexpr uint32_t LS_MIN_MS = 15;            // shorter waits are not worth a light sleep
constexpr uint32_t SERIAL_HOLD_MS = 10000;    // no light sleep this long after serial input
constexpr uint32_t USB_SETTLE_MS = 3000;      // unplugged this long before we count as on battery
constexpr uint16_t VBAT_CUTOFF_MV = 3300;     // below this for 30 s on battery: deep sleep (protects the cell)
constexpr uint32_t VBAT_CUTOFF_MS = 30000;
constexpr uint32_t EST_WINDOW_MS = 1000;

PowerMode g_mode = PowerMode::BALANCED;
int8_t g_gps_override = -1;                   // -1: follow the mode, else GpsPolicy
int8_t g_builtin_override = -1;               // -1: follow the mode, 0 off, 1 on
bool g_ls_allowed = true;
bool g_cutoff = true;
uint16_t g_cap_mah = 1000;

PowerState g_state = PowerState::ACTIVE;
uint8_t g_holds = 0;
uint32_t g_last_activity = 0, g_serial_until = 0, g_state_since = 0;
uint32_t g_state_ms[3] = {0, 0, 0};
uint32_t g_wakes[8] = {0};
uint16_t g_cpu = 0;

SemaphoreHandle_t g_wake_sem = nullptr;
uint32_t g_idle_us = 0;
bool g_idle_slept = false;

// light sleep statistics
uint32_t g_ls_count = 0, g_ls_wake_gpio = 0, g_ls_wake_timer = 0;
uint64_t g_ls_total_us = 0;
uint64_t g_boot_us = 0;

// VEXT
bool g_vext = true;
uint32_t g_vext_epoch = 0;
uint32_t g_vext_off_ms = 0, g_vext_off_at = 0;

// USB
bool g_usb = true;
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
uint32_t g_usb_seen = 0;
uint16_t g_usb_last_sof = 0xFFFF;
#endif

// battery
uint16_t g_vbat_mv = 0;
#if POWER_HAS_VBAT
float g_vbat_ema = 0;
uint32_t g_vbat_at = 0;
uint8_t g_vbat_bad_streak = 0;
#endif
uint8_t g_vbat_good_streak = 0;
uint8_t g_vbat_phase = 0;   // 0 idle, 1 divider on (settling)
uint32_t g_low_since = 0;
bool g_low_warned = false;
uint32_t g_shutdown_at = 0;

// current estimate
float g_est_ma = 0, g_est_avg_ma = 0;
uint32_t g_est_at = 0;
uint64_t g_ls_us_window = 0;

const ModeCfg &cfg() { return MODES[(int)g_mode]; }

Preferences &store() {
  static Preferences p;
  static bool open = false;
  if (!open) open = p.begin("power", false);
  return p;
}

const char *state_name(PowerState s) {
  return s == PowerState::ACTIVE ? "ACTIVE" : s == PowerState::DIM ? "DIM" : "SLEEP";
}
const char *gps_name(GpsPolicy g) { return g == GpsPolicy::ALWAYS ? "always" : g == GpsPolicy::DUTY ? "duty" : "off"; }

void set_cpu(uint16_t mhz) {
  if (mhz == g_cpu) return;
  // 80/160/240 MHz all keep APB at 80 MHz: SPI, LEDC, UART, I2C dividers and USB stay as they are.
  if (setCpuFrequencyMhz(mhz)) g_cpu = mhz;
}

// ---- USB ----
void update_usb(uint32_t now) {
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
  // Read the ESP32-S3 USB-Serial/JTAG hardware SOF frame counter directly (increments every 1 ms
  // while a USB host is connected; HWCDC::isPlugged() stays false unless ESP-IDF's USJ driver is installed).
  // A dumb charge-only cable sends no SOF frames and counts as battery (fine: light sleep is then allowed).
  const uint16_t sof = USB_SERIAL_JTAG.fram_num.sof_frame_index;
  if (g_usb_last_sof != 0xFFFF && sof != g_usb_last_sof) g_usb_seen = now ? now : 1;
  g_usb_last_sof = sof;
  g_usb = g_usb_seen && (int32_t)(now - g_usb_seen) < (int32_t)USB_SETTLE_MS;
#else
  (void)now;
  g_usb = true;   // UART bridge (DevKit): can't tell, and light sleep would break the UART: assume powered
#endif
}

// ---- battery ----
uint8_t lipo_pct(uint16_t mv) {
  // Resting LiPo curve (1S, light load ~20-60 mA).
  static const uint16_t MV[] = {3300, 3500, 3610, 3690, 3730, 3760, 3790, 3830, 3870, 3930, 4000, 4100, 4190};
  static const uint8_t PCT[] = {0, 2, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
  if (mv <= MV[0]) return 0;
  for (size_t i = 1; i < sizeof(MV) / sizeof(MV[0]); i++)
    if (mv < MV[i]) return PCT[i - 1] + (uint32_t)(PCT[i] - PCT[i - 1]) * (mv - MV[i - 1]) / (MV[i] - MV[i - 1]);
  return 100;
}

#if POWER_HAS_VBAT
void vbat_divider(bool on) {
  // V1.1: GPIO 2 HIGH switches the divider in; pulled like Meshtastic (ADC_USE_PULLUP) rather than driven.
  pinMode(PIN_VBAT_CTRL, on ? INPUT_PULLUP : INPUT_PULLDOWN);
}

uint16_t vbat_read_now() {
  uint32_t sum = 0;
  uint32_t lo = UINT32_MAX, hi = 0;
  for (int i = 0; i < 8; i++) {
    const uint32_t mv = analogReadMilliVolts(PIN_VBAT_ADC);   // eFuse-calibrated
    sum += mv;
    if (mv < lo) lo = mv;
    if (mv > hi) hi = mv;
  }
  // >80 mV raw (~400 mV VBAT) spread across 8 back-to-back reads indicates an open/pulsing charger pin (no LiPo).
  if (hi - lo > 80) return 0;
  return (uint16_t)(sum / 8 * VBAT_DIVIDER);
}

void vbat_take(uint16_t mv) {
  if (mv < 2500 || mv > 4500) {   // no battery, floating pin, or divider not switched in
    g_vbat_good_streak = 0;
    if (g_vbat_bad_streak < 255) g_vbat_bad_streak++;
    if (g_vbat_bad_streak >= 3) {
      g_vbat_mv = 0;
      g_vbat_ema = 0;
    }
    return;
  }
  g_vbat_bad_streak = 0;
  if (g_vbat_good_streak < 255) g_vbat_good_streak++;
  g_vbat_ema = g_vbat_ema <= 0 ? mv : g_vbat_ema * 0.8f + mv * 0.2f;
  g_vbat_mv = (uint16_t)(g_vbat_ema + 0.5f);
}
#endif

void service_vbat(uint32_t now) {
#if POWER_HAS_VBAT
  if (g_vbat_phase == 0) {
    const uint32_t period = g_state == PowerState::SLEEP ? 60000 : 10000;
    if (now - g_vbat_at < period) return;
    vbat_divider(true);
    g_vbat_phase = 1;
    g_vbat_at = now;
  } else if (now - g_vbat_at >= 10) {   // 390k/100k + ADC sample cap: let it settle
    vbat_take(vbat_read_now());
    vbat_divider(false);
    g_vbat_phase = 0;
    g_vbat_at = now;
  }
#else
  (void)now;
#endif
}

// ---- VEXT + shared SPI pin parking ----
#if POWER_CAN_GATE_VEXT
const uint8_t PARK_PINS[] = {PIN_TFT_CLK, PIN_TFT_MOSI};
uint32_t g_park_sel[2];
bool g_parked = false;

// VEXT off: the built-in TFT is unpowered but still on CLK/MOSI/DC. Any of them high would feed it (and the
// rest of the VEXT rail) through its ESD diodes. The main screen is asleep (no SPI traffic), so CLK and MOSI
// can be taken off SPI3 and held low; DC is a plain GPIO.
void park_spi() {
  if (g_parked) return;
  display_flush_sync();
  for (size_t i = 0; i < sizeof(PARK_PINS); i++) {
    const uint8_t p = PARK_PINS[i];
    g_park_sel[i] = GPIO.func_out_sel_cfg[p].val;   // SPI3 routing, restored by unpark_spi()
    gpio_set_level((gpio_num_t)p, 0);
    gpio_set_direction((gpio_num_t)p, GPIO_MODE_INPUT_OUTPUT);   // also routes the pad to plain GPIO out
    gpio_set_level((gpio_num_t)p, 0);
  }
  gpio_set_level((gpio_num_t)PIN_TFT_DC, 0);
  g_parked = true;
}

void unpark_spi() {
  if (!g_parked) return;
  for (size_t i = 0; i < sizeof(PARK_PINS); i++) GPIO.func_out_sel_cfg[PARK_PINS[i]].val = g_park_sel[i];
  g_parked = false;
}
#endif

#if defined(PIN_VEXT_CTRL)
void vext_write(bool on) { digitalWrite(PIN_VEXT_CTRL, on ? HIGH : LOW); }
#endif

// ---- state machine ----
void enter_state(PowerState s, uint32_t now) {
  if (s == g_state) return;
  g_state_ms[(int)g_state] += now - g_state_since;
  g_state_since = now;
  g_state = s;
}

void apply_cpu() {
  const ModeCfg &m = cfg();
  uint16_t want = m.cpu_idle;
  if (g_state == PowerState::ACTIVE) want = display_touch_busy() ? m.cpu_burst : m.cpu_active;
  set_cpu(want);
}

float estimate_ma() {
  CorePowerInfo ci;
  core_power_info(&ci);
  float mcu = g_cpu >= 240 ? 32.f : g_cpu >= 160 ? 25.f : 19.f;
  float ma = mcu;
  if (ci.ble_on) ma += 8.f;
  ma += g_state == PowerState::ACTIVE ? 24.f : g_state == PowerState::DIM ? 8.f : 0.05f;
  if (power_builtin_enabled()) ma += 12.f;
  if (ci.gnss_on) ma += 33.f;
  else if (ci.gnss_reset) ma += 10.f;
#if defined(BOARD_HELTEC_TRACKER)
  ma += 4.6f;   // SX1262 RX
  const uint32_t up_ms = millis();
  if (up_ms) ma += 118.f * ci.radio_tx_ms / (float)up_ms;
#endif
  if (ci.accel) ma += 0.03f;
  ma += 1.0f;
  return ma;
}

void update_estimate(uint32_t now) {
  if (now - g_est_at < EST_WINDOW_MS) return;
  const uint32_t win_ms = now - g_est_at;
  float ma = estimate_ma();
  // Share of the window spent in light sleep: the MCU (and nothing else) drops to ~0.3 mA there.
  float f = win_ms ? (float)(g_ls_us_window / 1000ULL) / win_ms : 0;
  if (f > 1) f = 1;
  const float mcu = g_cpu >= 240 ? 32.f : g_cpu >= 160 ? 25.f : 19.f;
  ma -= f * (mcu - 0.3f);
  g_est_ma = ma;
  g_est_avg_ma = g_est_avg_ma <= 0 ? ma : g_est_avg_ma + (ma - g_est_avg_ma) * 0.02f;   // ~1 min
  g_ls_us_window = 0;
  g_est_at = now;
}

void shutdown_now() {
  Serial.printf("# pwr: battery empty (%u mV) -> deep sleep, press USER to start again\n", g_vbat_mv);
  Serial.flush();
  core_prepare_shutdown();
#ifndef BUILTIN_SCREEN
  display_set_brightness(0);
#endif
#if defined(BOARD_HELTEC_TRACKER)
  vext_write(false);
  for (gpio_num_t p : {(gpio_num_t)PIN_VEXT_CTRL, (gpio_num_t)PIN_TFT_BL, (gpio_num_t)PIN_BUILTIN_TFT_BL}) {
    gpio_set_direction(p, GPIO_MODE_OUTPUT);
    gpio_set_level(p, 0);
    gpio_hold_en(p);
  }
  gpio_set_level((gpio_num_t)PIN_LORA_NSS, 1);   // SX1262 stays asleep
  gpio_hold_en((gpio_num_t)PIN_LORA_NSS);
  gpio_deep_sleep_hold_en();
#endif
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_BUTTON, 0);
  esp_deep_sleep_start();
}

void service_battery(uint32_t now) {
  if (!g_vbat_mv || g_usb) {
    g_low_since = 0;
    g_low_warned = false;
    return;
  }
  if (power_low_battery() && !g_low_warned) {
    g_low_warned = true;
    Serial.printf("# pwr: battery low %u mV %d%%\n", g_vbat_mv, power_vbat_pct());
  }
  // Require >= 3 consecutive steady valid samples before arming the 3.30 V deep-sleep cutoff.
  if (!g_cutoff || g_vbat_mv >= VBAT_CUTOFF_MV || g_vbat_good_streak < 3) {
    g_low_since = 0;
    return;
  }
  if (!g_low_since) g_low_since = now ? now : 1;
  if ((int32_t)(now - g_low_since) >= (int32_t)VBAT_CUTOFF_MS && !g_shutdown_at) {
    g_shutdown_at = now + 400;   // let display.cpp put the panel to sleep first
    enter_state(PowerState::SLEEP, now);
  }
}

bool can_light_sleep(uint32_t now) {
  if (!cfg().light_sleep || !g_ls_allowed) return false;
  if (g_state != PowerState::SLEEP || g_holds || g_shutdown_at) return false;
  if (g_usb) return false;                                 // USB-Serial-JTAG drops off the bus in light sleep
  if ((int32_t)(now - g_serial_until) < 0) return false;
  if (g_vext && power_gps_policy() != GpsPolicy::OFF) {
    CorePowerInfo ci;
    core_power_info(&ci);
    if (ci.gnss_on) return false;                          // the UART would lose NMEA while asleep
  }
  if (g_vbat_phase) return false;                          // divider settling
  return true;
}

// Returns true when it light-slept.
bool light_sleep(uint32_t ms) {
  if (!core_light_sleep_begin(&ms)) return false;
  if (ms < LS_MIN_MS || !display_prepare_light_sleep()) {
    core_light_sleep_end();
    return false;
  }
  gpio_wakeup_enable((gpio_num_t)PIN_BUTTON, GPIO_INTR_LOW_LEVEL);   // polled pin: no interrupt to disable
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
  const int64_t t0 = esp_timer_get_time();
  esp_light_sleep_start();
  const int64_t dt = esp_timer_get_time() - t0;
  const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  const bool btn_low = digitalRead(PIN_BUTTON) == LOW;
#if defined(PIN_LORA_DIO1)
  const bool dio1_hi = digitalRead(PIN_LORA_DIO1) == HIGH;
#else
  const bool dio1_hi = false;
#endif
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
  gpio_wakeup_disable((gpio_num_t)PIN_BUTTON);
  // Restore radio + display interrupts FIRST, before any wake activity touches VEXT, SPI3, or CPU clock.
  core_light_sleep_end();
  const bool pen_low = display_resume_from_light_sleep();
  g_ls_count++;
  g_ls_total_us += dt;
  g_ls_us_window += dt;
  if (cause == ESP_SLEEP_WAKEUP_GPIO) g_ls_wake_gpio++;
  else g_ls_wake_timer++;
  if (btn_low) {
    power_note_activity(PowerWake::BUTTON);
  } else if (pen_low || (cause == ESP_SLEEP_WAKEUP_GPIO && !dio1_hi)) {
    // Either PEN is still low, or a brief tap/button click woke via GPIO and released before resume ran.
    power_note_activity(PowerWake::TOUCH);
  }
  return true;
}

void load_settings() {
  Preferences &p = store();
  const uint8_t m = p.getUChar("mode", (uint8_t)PowerMode::BALANCED);
  g_mode = m <= 2 ? (PowerMode)m : PowerMode::BALANCED;
  g_gps_override = (int8_t)p.getChar("gps", -1);
  g_builtin_override = (int8_t)p.getChar("builtin", -1);
  g_ls_allowed = p.getBool("ls", true);
  g_cutoff = p.getBool("cutoff", true);
  g_cap_mah = p.getUShort("cap", 1000);
}

void print_stat() {
  const uint32_t now = millis();
  CorePowerInfo ci;
  core_power_info(&ci);
  uint32_t st[3] = {g_state_ms[0], g_state_ms[1], g_state_ms[2]};
  st[(int)g_state] += now - g_state_since;
  const int8_t pct = power_vbat_pct();
  Serial.printf("# pwr: state=%s mode=%s cpu=%u MHz idle=%lus holds=0x%02X\n", state_name(g_state), cfg().name,
                (unsigned)g_cpu, (unsigned long)((now - g_last_activity) / 1000), (unsigned)g_holds);
  if (g_vbat_mv)
    Serial.printf("#   battery %u mV %d%% %s%s\n", g_vbat_mv, pct, g_usb ? "USB" : "battery",
                  power_low_battery() ? " LOW" : "");
  else
    Serial.printf("#   battery unknown, %s\n", g_usb ? "USB" : "battery");
  Serial.printf("#   gps=%s%s gnss=%s phase=%u ttff=%lu ms gnss_on=%lus vext=%s(epoch %lu, off %lus)\n",
                gps_name(power_gps_policy()), g_gps_override >= 0 ? "(set)" : "",
                ci.gnss_on ? "on" : ci.gnss_reset ? "reset" : "off", (unsigned)ci.gnss_phase,
                (unsigned long)ci.ttff_last_ms, (unsigned long)(ci.gnss_on_ms / 1000), g_vext ? "on" : "off",
                (unsigned long)g_vext_epoch,
                (unsigned long)((g_vext_off_ms + (g_vext ? 0 : now - g_vext_off_at)) / 1000));
  Serial.printf("#   ble=%s builtin=%s%s accel=%s moving=%s still_fix=%s pos_every=%lus radio_tx=%lu ms rx=%lu\n",
                ci.ble_on ? "on" : "off", power_builtin_enabled() ? "on" : "off",
                g_builtin_override >= 0 ? "(set)" : "", ci.accel ? "yes" : "no", ci.moving ? "yes" : "no",
                ci.still_fix ? "yes" : "no", (unsigned long)(ci.pos_interval_ms / 1000),
                (unsigned long)ci.radio_tx_ms, (unsigned long)ci.radio_rx_count);
  Serial.printf("#   time ACTIVE %lus DIM %lus SLEEP %lus, light sleep %lus in %lu naps (gpio %lu, timer %lu)%s\n",
                (unsigned long)(st[0] / 1000), (unsigned long)(st[1] / 1000), (unsigned long)(st[2] / 1000),
                (unsigned long)(g_ls_total_us / 1000000ULL), (unsigned long)g_ls_count,
                (unsigned long)g_ls_wake_gpio, (unsigned long)g_ls_wake_timer, g_ls_allowed ? "" : " (LS off)");
  Serial.printf("#   wakes touch=%lu button=%lu msg=%lu findme=%lu setup=%lu ui=%lu\n", (unsigned long)g_wakes[0],
                (unsigned long)g_wakes[1], (unsigned long)g_wakes[2], (unsigned long)g_wakes[3],
                (unsigned long)g_wakes[4], (unsigned long)g_wakes[5]);
  const float avg = g_est_avg_ma > 0 ? g_est_avg_ma : g_est_ma;
  if (pct >= 0 && avg > 0)
    Serial.printf("#   est. now %.1f mA, avg %.1f mA -> %.1f h left of %u mAh (PWR CAP)\n", g_est_ma, avg,
                  pct / 100.f * g_cap_mah / avg, (unsigned)g_cap_mah);
  else
    Serial.printf("#   est. now %.1f mA, avg %.1f mA -> %.1f h on %u mAh (PWR CAP)\n", g_est_ma, avg,
                  avg > 0 ? g_cap_mah / avg : 0.f, (unsigned)g_cap_mah);
}

void print_help() {
  Serial.println("# PWR STAT                      state, CPU, battery, GNSS, estimated mA + hours left");
  Serial.println("# PWR MODE perf|balanced|ultra  power profile (stored)");
  Serial.println("# PWR SLEEP | PWR WAKE          screen off now / on now");
  Serial.println("# PWR BUILTIN on|off|auto       built-in 0.96\" status screen (auto = by mode)");
  Serial.println("# PWR GPS always|duty|off|auto  GNSS: always on / duty cycled while the screen sleeps / off");
  Serial.println("# PWR LS on|off                 allow light sleep (battery only, GNSS off)");
  Serial.println("# PWR CUTOFF on|off             deep sleep below 3.30 V on battery");
  Serial.println("# PWR CAP <mAh>                 battery capacity for the hours-left estimate");
}

}  // namespace

// ============================================================================

void power_begin() {
  g_boot_us = esp_timer_get_time();
  g_wake_sem = xSemaphoreCreateBinary();
  load_settings();
  const uint32_t now = millis();
  g_last_activity = now;
  g_state_since = now;
  g_est_at = now;
  update_usb(now);   // prime SOF counter before the 10 ms VBAT settle delay
#if POWER_HAS_VBAT
  analogSetPinAttenuation(PIN_VBAT_ADC, ADC_2_5db);   // 0..~1.25 V: VBAT 4.2 V / 5.12 = 0.82 V
  vbat_divider(true);
  delay(10);
  vbat_take(vbat_read_now());
  vbat_divider(false);
  g_vbat_at = now;
#else
  delay(3);
#endif
  update_usb(millis());   // detect USB host immediately from SOF advance during the settle delay
#if defined(PIN_VEXT_CTRL)
  g_vext = digitalRead(PIN_VEXT_CTRL) == HIGH;
#endif
  apply_cpu();
  Serial.printf("# pwr: mode %s, cpu %u MHz, battery %u mV (%d%%), %s\n", cfg().name, (unsigned)g_cpu, g_vbat_mv,
                power_vbat_pct(), g_usb ? "USB" : "battery");
}

void power_loop() {
  const uint32_t now = millis();
  static uint32_t usb_at = 0;
  if (now - usb_at >= 250) {
    usb_at = now;
    update_usb(now);
  }
  if (g_shutdown_at) {
    if ((int32_t)(now - g_shutdown_at) >= 0) shutdown_now();
    return;
  }
  if (g_holds) g_last_activity = now;
  const uint32_t idle = now - g_last_activity;
  const ModeCfg &m = cfg();
  PowerState want = PowerState::ACTIVE;
  if (m.sleep_ms && idle >= m.sleep_ms) want = PowerState::SLEEP;
  else if (m.dim_ms && idle >= m.dim_ms) want = PowerState::DIM;
  enter_state(want, now);
  apply_cpu();
  service_vbat(now);
  service_battery(now);
  update_estimate(now);
}

void power_idle(uint32_t max_ms) {
  const int64_t t0 = esp_timer_get_time();
  g_idle_slept = false;
  if (g_state != PowerState::SLEEP) {
    delay(max_ms > 2 ? 2 : (max_ms == 0 ? 1 : max_ms));   // as before: the touch UI stays snappy
  } else {
    const uint32_t now = millis();
    uint32_t wait = max_ms ? max_ms : cfg().idle_cap_ms;
    if (can_light_sleep(now)) {
      const uint32_t ls = (max_ms == 0 || max_ms > LS_MAX_MS) ? LS_MAX_MS : max_ms;
      g_idle_slept = light_sleep(ls);
    }
    if (!g_idle_slept) {
      if (wait > cfg().idle_cap_ms) wait = cfg().idle_cap_ms;
      // Waits in the FreeRTOS idle task (WAITI) until the time is up or an ISR/the radio task gives the semaphore.
      if (g_wake_sem) xSemaphoreTake(g_wake_sem, pdMS_TO_TICKS(wait));
      else delay(wait);
    }
  }
  g_idle_us = (uint32_t)(esp_timer_get_time() - t0);
}

uint32_t power_idle_last_us() { return g_idle_us; }
bool power_idle_last_slept() { return g_idle_slept; }

void power_note_activity(PowerWake src) {
  const uint32_t now = millis();
  if (src == PowerWake::SERIAL_IO) {
    g_serial_until = now + SERIAL_HOLD_MS;
    return;
  }
  if (g_shutdown_at) return;
  if ((int)src < 8 && g_state != PowerState::ACTIVE) g_wakes[(int)src]++;
  g_last_activity = now;
  if (g_state != PowerState::ACTIVE) {
    // VEXT and the shared SPI pins first: the caller may touch the bus right after this returns.
    if (!g_vext) power_vext_set(true);
    enter_state(PowerState::ACTIVE, now);
    apply_cpu();
  }
}

void IRAM_ATTR power_wake_from_isr() {
  if (!g_wake_sem) return;
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(g_wake_sem, &woken);
  if (woken) portYIELD_FROM_ISR();
}

void power_wake() {
  if (g_wake_sem) xSemaphoreGive(g_wake_sem);
}

void power_hold(uint8_t bits, bool on) {
  const uint8_t before = g_holds;
  g_holds = on ? (g_holds | bits) : (g_holds & ~bits);
  if (on && g_holds != before && g_state != PowerState::ACTIVE) {
    // A hold also wakes (setup opened by serial, find-me): same path as activity.
    const uint32_t now = millis();
    g_last_activity = now;
    if (!g_vext) power_vext_set(true);
    enter_state(PowerState::ACTIVE, now);
    apply_cpu();
  }
}

PowerState power_state() { return g_state; }
bool power_is_sleeping() { return g_state == PowerState::SLEEP; }
PowerMode power_mode() { return g_mode; }
GpsPolicy power_gps_policy() { return g_gps_override >= 0 ? (GpsPolicy)g_gps_override : cfg().gps; }
uint8_t power_dim_brightness() { return cfg().dim_level; }

bool power_builtin_enabled() {
  const bool wanted = g_builtin_override >= 0 ? g_builtin_override == 1 : cfg().builtin;
  return wanted && g_vext && g_state != PowerState::SLEEP;
}
bool power_vext_on() { return g_vext; }
uint32_t power_vext_epoch() { return g_vext_epoch; }

uint16_t power_vbat_mv() { return g_vbat_mv; }
int8_t power_vbat_pct() { return g_vbat_mv ? (int8_t)lipo_pct(g_vbat_mv) : -1; }
bool power_on_usb() { return g_usb; }
bool power_low_battery() { return g_vbat_mv && !g_usb && lipo_pct(g_vbat_mv) <= 15; }

bool power_vext_can_gate() {
#if POWER_CAN_GATE_VEXT
  // Wait until display_sync_power() has already sent DISPOFF+SLPIN and released SPI3.
  return g_state == PowerState::SLEEP && display_is_asleep() && !g_holds && !g_shutdown_at;
#else
  return false;
#endif
}

bool power_vext_set(bool on) {
  if (on == g_vext) return true;
#if POWER_CAN_GATE_VEXT
  const uint32_t now = millis();
  if (!on) {
    if (!power_vext_can_gate()) return false;
    core_vext_changed(false);   // GNSS UART stopped, its pins high-impedance
    // Built-in TFT pins low: CS high would feed the unpowered panel.
    for (uint8_t p : {(uint8_t)PIN_BUILTIN_TFT_CS, (uint8_t)PIN_BUILTIN_TFT_RST, (uint8_t)PIN_BUILTIN_TFT_BL}) {
      pinMode(p, OUTPUT);
      digitalWrite(p, LOW);
    }
    park_spi();
    vext_write(false);
    g_vext = false;
    g_vext_off_at = now;
    return true;
  }
  vext_write(true);
  delay(10);   // let VEXT LDO and decoupling caps ramp before driving CS/SPI/GNSS pins high
  unpark_spi();
  digitalWrite(PIN_BUILTIN_TFT_CS, HIGH);   // deselected; RST stays low until display.cpp re-inits the panel
  g_vext = true;
  g_vext_epoch++;
  g_vext_off_ms += now - g_vext_off_at;
  core_vext_changed(true);
  return true;
#else
  return false;
#endif
}

bool power_serial_cmd(const char *line) {
  if (strncmp(line, "PWR", 3) != 0 || (line[3] != 0 && line[3] != ' ')) return false;
  const char *arg = line[3] ? line + 4 : "";
  Preferences &p = store();
  if (!*arg || !strcmp(arg, "STAT")) {
    print_stat();
  } else if (!strcmp(arg, "HELP")) {
    print_help();
  } else if (!strncmp(arg, "MODE ", 5)) {
    const char *m = arg + 5;
    int idx = !strcasecmp(m, "perf") ? 0 : !strcasecmp(m, "balanced") ? 1 : !strcasecmp(m, "ultra") ? 2 : -1;
    if (idx < 0) {
      Serial.println("ERR PWR MODE perf|balanced|ultra");
      return true;
    }
    g_mode = (PowerMode)idx;
    p.putUChar("mode", (uint8_t)idx);
    apply_cpu();
    Serial.printf("# pwr: mode %s (cpu %u/%u/%u MHz, dim %lus, sleep %lus, gps %s)\n", cfg().name,
                  cfg().cpu_active, cfg().cpu_burst, cfg().cpu_idle, (unsigned long)(cfg().dim_ms / 1000),
                  (unsigned long)(cfg().sleep_ms / 1000), gps_name(power_gps_policy()));
  } else if (!strcmp(arg, "SLEEP")) {
    if (g_holds) Serial.printf("# pwr: held awake (0x%02X)\n", (unsigned)g_holds);
    g_last_activity = millis() - cfg().sleep_ms;
  } else if (!strcmp(arg, "WAKE")) {
    power_note_activity(PowerWake::UI);
  } else if (!strncmp(arg, "BUILTIN ", 8)) {
    const char *v = arg + 8;
    g_builtin_override = !strcasecmp(v, "on") ? 1 : !strcasecmp(v, "off") ? 0 : -1;
    p.putChar("builtin", g_builtin_override);
    if (g_builtin_override == 1 && !g_vext && g_state != PowerState::SLEEP) power_vext_set(true);
    Serial.printf("# pwr: built-in screen %s\n", power_builtin_enabled() ? "on" : "off");
  } else if (!strncmp(arg, "GPS ", 4)) {
    const char *v = arg + 4;
    int8_t g = !strcasecmp(v, "always") ? 0 : !strcasecmp(v, "duty") ? 1 : !strcasecmp(v, "off") ? 2 : -1;
    if (g >= 1 && !POWER_CAN_GATE_VEXT)
      Serial.println("# pwr: this wiring can't switch VEXT: the GNSS stays powered (off = held in reset)");
    g_gps_override = g;
    p.putChar("gps", g);
    Serial.printf("# pwr: gps %s\n", gps_name(power_gps_policy()));
  } else if (!strncmp(arg, "LS ", 3)) {
    g_ls_allowed = !strcasecmp(arg + 3, "on");
    p.putBool("ls", g_ls_allowed);
    Serial.printf("# pwr: light sleep %s\n", g_ls_allowed ? "allowed" : "off");
  } else if (!strncmp(arg, "CUTOFF ", 7)) {
    g_cutoff = !strcasecmp(arg + 7, "on");
    p.putBool("cutoff", g_cutoff);
    Serial.printf("# pwr: battery cut-off %s\n", g_cutoff ? "on" : "off");
  } else if (!strncmp(arg, "CAP ", 4)) {
    const int v = atoi(arg + 4);
    if (v < 50 || v > 20000) {
      Serial.println("ERR PWR CAP 50..20000");
      return true;
    }
    g_cap_mah = (uint16_t)v;
    p.putUShort("cap", g_cap_mah);
    Serial.printf("# pwr: capacity %u mAh\n", (unsigned)g_cap_mah);
  } else {
    Serial.println("ERR unknown PWR command (PWR HELP)");
  }
  return true;
}
