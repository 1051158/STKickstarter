#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>   // esp_reset_reason()
#include <esp_timer.h>
#include <driver/gpio.h>
#include <math.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <src/indev/lv_indev_private.h>   // long_press_repeat_time has no setter in LVGL 9.2
#include "display.h"
#include "power.h"
#include "builtin_status.h"
#include "boards/board.h"

/* ---- panel settings: change these if the picture looks wrong ---- */
#define BUILTIN_ROTATION 1   // built-in 0.96" screen: 1 or 3 (3 if its text is upside down)
#define BUILTIN_OFFSET_X 26  // built-in screen: coloured noise on a long side -> change by 1-2
#define BUILTIN_OFFSET_Y 1   // coloured noise on a short side -> change by 1
#define TFT_INVERT     false  // true if colours look negative
#define TFT_RGB_ORDER  false  // true if red and blue are swapped
#define TFT_OFFSET_X   2      // picture shifted: the ZJY180 needs 2 px right, 1 px down
#define TFT_OFFSET_Y   1      // (more: raise these; too far: lower them)

#ifndef TFT_SPI_FREQ
#define TFT_SPI_FREQ   27000000  // lower to 20000000 if you see stripes
#endif

/* ---- touch settings (resistive XPT2046) ----
 * Every value with #ifndef can be set from platformio.ini (-D NAME=value);
 * the pressure thresholds also at run time with "TOUCH Z <on> <hold>".
 *
 *   TOUCH_Z_ON        pressure (Z1 + 4095 - Z2) a new touch needs, at the start AND
 *                     at the end of each read, so readings taken while the film is
 *                     being let go (they drift) are thrown away
 *   TOUCH_Z_HOLD      lower pressure that keeps a touch going (hysteresis)
 *   TOUCH_SPREAD_MAX  the middle 3 of 5 samples must lie this close (raw units, ~28 per px)
 *   TOUCH_SPI_FREQ    the XPT2046 allows 2.5 MHz; use 1000000 with long wires
 *   TOUCH_LOG         1 = "# touch:" lines on Serial from the start ("TOUCH LOG on" does it at run time) */
#ifndef TOUCH_LOG
#define TOUCH_LOG 0
#endif
#ifndef TOUCH_SPI_FREQ
#define TOUCH_SPI_FREQ   2000000
#endif
#ifndef TOUCH_Z_ON
#define TOUCH_Z_ON       250
#endif
#ifndef TOUCH_Z_HOLD
#define TOUCH_Z_HOLD     140
#endif
#ifndef TOUCH_SPREAD_MAX
#define TOUCH_SPREAD_MAX 80
#endif
/* How a press starts, holds and ends (see touch_cb):
 *   TOUCH_POLL_MS            how often LVGL reads the touch
 *   TOUCH_SETTLE_PX          2 readings in a row this close start a press (10-20 ms)
 *   TOUCH_DEADZONE           a held press doesn't move for wobble smaller than this
 *   TOUCH_RELEASE_PEN_POLLS  PEN high on this many polls in a row = let go (10-20 ms)
 *   TOUCH_RELEASE_BOUNCE_MS  PEN still low but no good reading for this long = let go
 *   TOUCH_RELEASE_MISSES     without the PEN wire (TOUCH_NO_IRQ): readings missed = let go */
#ifndef TOUCH_POLL_MS
#define TOUCH_POLL_MS            10
#endif
#define TOUCH_SETTLE_PX          12
#define TOUCH_DEADZONE           6
#ifndef TOUCH_RELEASE_PEN_POLLS
#define TOUCH_RELEASE_PEN_POLLS  2
#endif
#ifndef TOUCH_RELEASE_BOUNCE_MS
#define TOUCH_RELEASE_BOUNCE_MS  40
#endif
#ifndef TOUCH_RELEASE_MISSES
#define TOUCH_RELEASE_MISSES     2       // 10-20 ms release with TOUCH_NO_IRQ (dual-Z rejects lift-off)
#endif
#define TOUCH_BUSY_MS            1500    // display_touch_busy(): this long after the last touch
#define TOUCH_LOST_TAP_US        25000   // PEN low this long without a press = a lost tap
/* Calibration: 4 crosses TOUCH_CAL_INSET px in from the corners + one in the middle. */
#define TOUCH_CAL_INSET          12
#ifndef TOUCH_CAL_MAX_ERR
#define TOUCH_CAL_MAX_ERR        3       // px: the middle cross, predicted from the corners
#endif
#define TOUCH_CAL_MIN_SPAN       1500    // raw: smaller = a wrong tap (or a stored calibration that is wrong)

#ifdef TOUCH_NO_IRQ
#define TOUCH_HAS_PEN 0
#else
#define TOUCH_HAS_PEN 1
#endif

/* ======================================================================
 * Statistics ("TOUCH STAT")
 * ====================================================================== */
struct TouchStats {
  uint32_t since_ms;
  uint32_t polls, max_gap_ms;
  uint32_t reads, valid, rej_z, rej_spread, rej_range, spi_err;
  uint64_t read_us_sum;
  uint32_t read_us_max;
  uint32_t presses, releases, lost, blips, pen_low_no_read;
  uint64_t press_lat_sum, rel_lat_sum;
  uint32_t press_lat_max, press_lat_n, rel_lat_max, rel_lat_n;
};
static TouchStats st;

static uint32_t flush_n = 0, flush_us_max = 0;
static uint64_t flush_us_sum = 0;

/* ======================================================================
 * PEN wire: an edge interrupt timestamps when a touch really starts and ends
 * (for the latency numbers and to count taps that were lost while the loop
 * was busy). The XPT2046 lets go of PEN while it converts, so edges during a
 * read (and right after it) are ignored.
 * ====================================================================== */
static volatile bool pen_reading = false;
static volatile uint32_t pen_read_end_us = 0;
static volatile bool pen_episode = false;       // a touch started (PEN fell) and hasn't been handled yet
static volatile uint32_t pen_fall_us = 0, pen_rise_us = 0;
static volatile bool pen_wake_irq = false;      // falling edge seen: wake power_idle / screen
static bool pen_isr_on = false;

[[maybe_unused]] static void IRAM_ATTR pen_isr(void *) {
  if (pen_reading) return;
  const uint32_t now = (uint32_t)esp_timer_get_time();
  if (now - pen_read_end_us < 300) return;
  if (!lgfx::gpio_in(PIN_TOUCH_IRQ)) {          // fell: touched
    if (!pen_episode) {
      pen_fall_us = now;
      pen_episode = true;
    }
    pen_rise_us = 0;
    pen_wake_irq = true;
#ifndef DISPLAY_TEST
    power_wake_from_isr();
#endif
  } else if (pen_episode) {                     // rose: let go (maybe)
    pen_rise_us = now;
  }
}

/* PEN level now: 0 = touched, 1 = not touched, -1 = no PEN wire in use. */
static int pen_level() {
#if TOUCH_HAS_PEN
  return lgfx::gpio_in(PIN_TOUCH_IRQ) ? 1 : 0;
#else
  return -1;
#endif
}

/* ======================================================================
 * XPT2046 driver: LovyanGFX's Touch_XPT2046 with a better read.
 *
 * One burst of 3-byte frames (24 clocks per conversion, all differential,
 * ADC kept on): Z1 Z2 | X x6 | Y x6 | Z1 Z2 | power down (PENIRQ back on).
 * 51 bytes, ~0.25 ms at 2 MHz, in one readBytes (the chip's limit is 64).
 *   - the first X and the first Y are thrown away (the film is still settling
 *     after the drivers switched)
 *   - x, y: average of the middle 3 of the 5 others
 *   - pressure z = Z1 + 4095 - Z2, the same everywhere on the screen. It must
 *     be high enough before AND after the X/Y samples: a finger being lifted
 *     gives drifting positions, those reads are dropped.
 *   - every result word has a 0 bit before and three 0 bits after the 12 data
 *     bits; anything else means a bad SPI line (counted, see TOUCH SPI).
 * Reading through the panel (tft.getTouch / getTouchRaw) ends a running
 * screen transfer first and keeps the TFT deselected: safe with DMA.
 * ====================================================================== */
struct TouchRead {
  bool read;        // the chip was read (PEN was low, or no PEN wire)
  bool valid;
  uint16_t x, y;    // raw, trimmed means
  uint16_t z_start, z_end;
  uint16_t spread_x, spread_y;
  uint16_t z1, z2;
  uint8_t bad_bits;
};

static inline uint16_t word12(const uint8_t *f, uint8_t *bad) {
  if ((f[1] & 0x80) || (f[2] & 0x07)) (*bad)++;
  return (uint16_t)(((f[1] << 8) | f[2]) >> 3) & 0x0FFF;
}

static void sort5(uint16_t *v) {
  for (int i = 1; i < 5; i++)
    for (int j = i; j > 0 && v[j] < v[j - 1]; j--) {
      const uint16_t t = v[j];
      v[j] = v[j - 1];
      v[j - 1] = t;
    }
}

class Touch_XPT2046_Fast : public lgfx::Touch_XPT2046 {
public:
  uint16_t z_threshold = TOUCH_Z_ON;   // set by touch_cb: Z_ON when idle, Z_HOLD while pressed
  TouchRead last = {};

  bool init(void) override {
    if (!lgfx::Touch_XPT2046::init()) return false;
    // PENIRQ needs a pull-up (10-100 kOhm); LovyanGFX makes it a plain input.
    if (_cfg.pin_int >= 0) gpio_pullup_en((gpio_num_t)_cfg.pin_int);
    return true;
  }

  uint_fast8_t getTouchRaw(lgfx::touch_point_t *tp, uint_fast8_t count) override {
    if (!_inited || count == 0) return 0;
    tp->size = 0;
    last.read = false;
    last.valid = false;
    if (_cfg.pin_int >= 0 && lgfx::gpio_in(_cfg.pin_int)) return 0;   // PEN high: nothing touches

    static constexpr int FRAMES = 17;
    static constexpr uint8_t CMD[FRAMES] = {0xB1, 0xC1,                                // Z1 Z2
                                            0xD1, 0xD1, 0xD1, 0xD1, 0xD1, 0xD1,        // X
                                            0x91, 0x91, 0x91, 0x91, 0x91, 0x91,        // Y
                                            0xB1, 0xC1,                                // Z1 Z2
                                            0xD0};                                     // power down
    uint8_t d[FRAMES * 3];
    for (int i = 0; i < FRAMES; i++) {
      d[i * 3] = CMD[i];
      d[i * 3 + 1] = 0;
      d[i * 3 + 2] = 0;
    }
    const uint32_t t0 = (uint32_t)esp_timer_get_time();
    transfer(d, sizeof(d));
    const uint32_t us = (uint32_t)esp_timer_get_time() - t0;
    st.reads++;
    st.read_us_sum += us;
    if (us > st.read_us_max) st.read_us_max = us;

    uint8_t bad = 0;
    uint16_t v[FRAMES];
    for (int i = 0; i < FRAMES; i++) v[i] = word12(&d[i * 3], &bad);
    if (bad) st.spi_err++;

    uint16_t xs[5], ys[5];
    for (int i = 0; i < 5; i++) {
      xs[i] = v[3 + i];   // v[2]: first X, thrown away
      ys[i] = v[9 + i];   // v[8]: first Y, thrown away
    }
    sort5(xs);
    sort5(ys);
    TouchRead r;
    r.read = true;
    r.bad_bits = bad;
    r.z1 = v[0];
    r.z2 = v[1];
    r.z_start = (uint16_t)LV_CLAMP(0, (int)v[0] + 4095 - (int)v[1], 8190);
    r.z_end = (uint16_t)LV_CLAMP(0, (int)v[14] + 4095 - (int)v[15], 8190);
    r.x = (uint16_t)((xs[1] + xs[2] + xs[3] + 1) / 3);
    r.y = (uint16_t)((ys[1] + ys[2] + ys[3] + 1) / 3);
    r.spread_x = xs[3] - xs[1];
    r.spread_y = ys[3] - ys[1];
    r.valid = false;
    if (r.z_start < z_threshold || r.z_end < z_threshold) {
      st.rej_z++;
    } else if (r.x < 100 || r.x > 4000 || r.y < 100 || r.y > 4000) {
      st.rej_range++;
    } else if (r.spread_x > TOUCH_SPREAD_MAX || r.spread_y > TOUCH_SPREAD_MAX) {
      st.rej_spread++;
    } else {
      r.valid = true;
      st.valid++;
    }
    last = r;
    if (!r.valid) return 0;
    tp->x = r.x;
    tp->y = r.y;
    tp->size = (uint16_t)LV_MAX(1, LV_MIN(r.z_start, r.z_end) >> 4);
    tp->id = 0;
    return 1;
  }

  /* n readings of one auxiliary channel (single-ended, internal reference on),
   * for "TOUCH SPI". The caller makes sure the bus is free (display_flush_sync). */
  void aux_read(uint8_t cmd, uint16_t *out, int n, uint32_t *bad_words) {
    int got = 0;
    while (got < n) {
      const int k = LV_MIN(18, n - got);
      uint8_t d[21 * 3];
      const int frames = k + 3;   // 2 warm-up frames + k + power down
      for (int i = 0; i < frames; i++) {
        d[i * 3] = (i == frames - 1) ? 0x80 : cmd;
        d[i * 3 + 1] = 0;
        d[i * 3 + 2] = 0;
      }
      transfer(d, frames * 3);
      for (int i = 0; i < k; i++) {
        uint8_t bad = 0;
        out[got + i] = word12(&d[(i + 2) * 3], &bad);
        *bad_words += bad;
      }
      got += k;
    }
  }

private:
  void transfer(uint8_t *d, size_t len) {
    pen_reading = true;
    lgfx::spi::beginTransaction(_cfg.spi_host, _cfg.freq, 0);
    lgfx::gpio_lo(_cfg.pin_cs);
    lgfx::spi::readBytes(_cfg.spi_host, d, len);
    lgfx::gpio_hi(_cfg.pin_cs);
    lgfx::spi::endTransaction(_cfg.spi_host);
    pen_read_end_us = (uint32_t)esp_timer_get_time();
    pen_reading = false;
  }
};

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7735S _panel;
  lgfx::Bus_SPI       _bus;
  lgfx::Light_PWM     _light;
  Touch_XPT2046_Fast  _touch;

public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host    = TFT_SPI_HOST;
      cfg.spi_mode    = 0;
      cfg.freq_write  = TFT_SPI_FREQ;
      cfg.freq_read   = 16000000;
      cfg.spi_3wire   = false;
      cfg.use_lock    = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk    = PIN_TFT_CLK;
      cfg.pin_mosi    = PIN_TFT_MOSI;
      cfg.pin_miso    = PIN_TFT_MISO;
      cfg.pin_dc      = PIN_TFT_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs          = PIN_TFT_CS;
      cfg.pin_rst         = PIN_TFT_RST;
      cfg.pin_busy        = -1;
      cfg.memory_width    = 132;   // the ST7735S has 132 x 162 pixels of memory,
      cfg.memory_height   = 162;   // the glass shows 128 x 160 of them
      cfg.panel_width     = DISPLAY_W;
      cfg.panel_height    = DISPLAY_H;
      cfg.offset_x        = TFT_OFFSET_X;
      cfg.offset_y        = TFT_OFFSET_Y;
      cfg.offset_rotation = 0;
      cfg.readable        = false;
      cfg.invert          = TFT_INVERT;
      cfg.rgb_order       = TFT_RGB_ORDER;
      cfg.dlen_16bit      = false;
      cfg.bus_shared      = true;   // touch shares the bus
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = PIN_TFT_BL;
      cfg.invert      = false;
      cfg.freq        = 12000;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _touch.config();
      cfg.x_min           = 300;    // raw range, refined by the calibration
      cfg.x_max           = 3900;
      cfg.y_min           = 300;
      cfg.y_max           = 3900;
#ifdef TOUCH_NO_IRQ
      cfg.pin_int         = -1;     // don't trust the PEN wire: poll the pressure instead
#else
      cfg.pin_int         = PIN_TOUCH_IRQ;
#endif
      cfg.bus_shared      = true;
      cfg.offset_rotation = 0;
      cfg.spi_host        = TFT_SPI_HOST;
      cfg.freq            = TOUCH_SPI_FREQ;
      cfg.pin_sclk        = PIN_TFT_CLK;
      cfg.pin_mosi        = PIN_TFT_MOSI;
      cfg.pin_miso        = PIN_TFT_MISO;
      cfg.pin_cs          = PIN_TOUCH_CS;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
  lgfx::Bus_SPI *bus() { return &_bus; }
  Touch_XPT2046_Fast *xpt() { return &_touch; }
};

static LGFX tft;
#define XPT (*tft.xpt())

static uint16_t z_on = TOUCH_Z_ON, z_hold = TOUCH_Z_HOLD;
static bool touch_log = TOUCH_LOG;
static bool touch_started = false;   // display_init / display_test_begin ran (not in env heltec_tracker_builtin)

/* Display power state (ACTIVE / DIM / SLEEP + smooth dimming + wake tap consumption) */
static uint8_t user_brightness = 200;
static uint8_t current_brightness = 200;
static bool panel_asleep = false;
static uint32_t wake_bl_at_ms = 0;            // ST7735 120 ms SLPOUT settle before DISPON + backlight
static uint32_t dim_step_ms = 0;
static bool wake_swallow_tap = false;         // consume the tap that woke a sleeping screen
static uint8_t wake_swallow_high = 0;
static bool light_sleep_armed = false;

#if defined(BOARD_HELTEC_TRACKER) && BUILTIN_STATUS
/* The Tracker's built-in 0.96" 80x160 ST7735S, on the same SPI bus as the
 * touch screen with its own chip-select. Same panel as the M5StickC:
 * 80x160 glass on a 132x162 ST7735S, offset 26/1, inverted colours. */
class LGFX_Builtin : public lgfx::LGFX_Device {
  lgfx::Panel_ST7735S _panel;
  lgfx::Bus_SPI       _bus;     // its own bus object on the same SPI host and pins
  lgfx::Light_PWM     _light;   // (one bus object shared by two panels hung the board)

public:
  void attach(lgfx::Bus_SPI *bus) {
    {
      auto cfg = bus->config();   // same host, pins and speed as the touch screen
      cfg.dma_channel = 0;        // no DMA: the host's DMA channel belongs to the touch screen's bus
      _bus.config(cfg);
    }
    _panel.setBus(&_bus);
    {
      auto cfg = _panel.config();
      cfg.pin_cs          = PIN_BUILTIN_TFT_CS;
      cfg.pin_rst         = PIN_BUILTIN_TFT_RST;
      cfg.pin_busy        = -1;
      cfg.panel_width     = 80;    // the glass
      cfg.panel_height    = 160;
      cfg.memory_width    = 132;   // the ST7735S chip behind it: the offsets and the
      cfg.memory_height   = 162;   // rotation are worked out from this
      cfg.offset_x        = BUILTIN_OFFSET_X;
      cfg.offset_y        = BUILTIN_OFFSET_Y;
      cfg.offset_rotation = 0;
      cfg.readable        = false;
      cfg.invert          = true;
      cfg.rgb_order       = false;
      cfg.dlen_16bit      = false;
      cfg.bus_shared      = true;
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = PIN_BUILTIN_TFT_BL;
      cfg.invert      = false;
      cfg.freq        = 12000;
      cfg.pwm_channel = 6;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    setPanel(&_panel);
  }
};
static LGFX_Builtin builtin;
static bool builtin_ok = false;
static bool builtin_asleep = false;
static uint32_t builtin_init_epoch = 0;
static uint32_t builtin_bl_at_ms = 0;

lgfx::LGFX_Device *display_builtin() {
  return (builtin_ok && !builtin_asleep && power_builtin_enabled()) ? &builtin : nullptr;
}

static void builtin_sync_power() {
  if (!touch_started) return;
  if (!power_builtin_enabled()) {
    builtin_bl_at_ms = 0;
    if (builtin_ok && !builtin_asleep) {
      if (power_vext_on()) {
        display_flush_sync();
        builtin.setBrightness(0);
        builtin.startWrite();
        builtin.writeCommand(0x28);   // DISPOFF
        builtin.endWrite();
        builtin.sleep();              // SLPIN
      } else {
        builtin.setBrightness(0);
      }
      builtin_asleep = true;
    }
    return;
  }
  if (!power_vext_on()) return;
  const uint32_t ep = power_vext_epoch();
  if (!builtin_ok || builtin_init_epoch != ep) {
    display_flush_sync();
    builtin_ok = builtin.init();
    if (builtin_ok) {
      builtin.setRotation(BUILTIN_ROTATION);
      builtin.setBrightness(180);
      builtin.fillScreen(TFT_BLACK);
      builtin_init_epoch = ep;
      builtin_asleep = false;
      builtin_bl_at_ms = 0;
      builtin_status_invalidate();
    }
    return;
  }
  if (builtin_asleep) {
    display_flush_sync();
    builtin.panel()->setSleep(false);   // SLPOUT (keep backlight off for 120 ms)
    delay(5);                           // ST7735S §10.1.11: >=5 ms before next SPI command
    builtin_bl_at_ms = (millis() + 120) | 1;
    builtin_asleep = false;
    builtin_status_invalidate();
  }
  if (builtin_bl_at_ms && (int32_t)(millis() - builtin_bl_at_ms) >= 0) {
    builtin_bl_at_ms = 0;
    display_flush_sync();
    builtin.startWrite();
    builtin.writeCommand(0x29);   // DISPON
    builtin.endWrite();
    builtin.setBrightness(180);
  }
}

/* Start-up steps on the built-in screen, so a board that hangs or restarts
 * shows where (Serial over USB is lost when the board restarts). */
static int step_y = 14;
void display_builtin_step(const char *text) {
  if (builtin_ok && !builtin_asleep && power_builtin_enabled()) {   // screen first: it works even when Serial doesn't
    display_flush_sync();   // the touch screen must let go of the bus first
    builtin.setTextColor(TFT_WHITE, TFT_BLACK);
    builtin.drawString(text, 4, step_y);
    step_y += 10;
    if (step_y > builtin.height() - 10) step_y = 14;
  }
  Serial.printf("# boot: %s\n", text);
}
#else
void display_builtin_step(const char *text) { Serial.printf("# boot: %s\n", text); }
lgfx::LGFX_Device *display_builtin() { return nullptr; }
static void builtin_sync_power() {}
#endif

/* ======================================================================
 * LVGL display: half-screen double buffers, sent with DMA while LVGL draws
 * the next strip.
 *
 * LVGL draws RGB565 little-endian; the panel wants the bytes the other way
 * round. Swapping in place (~40 us) lets LovyanGFX send the buffer straight
 * from memory with DMA. Otherwise it converts on the CPU in small pieces and
 * the "DMA" transfer keeps the CPU busy until the end.
 *
 * flush_ready is called at once: the next strip goes into the OTHER buffer,
 * and the next flush waits (waitDMA) until this one has been sent. The SPI
 * transaction stays open between strips; display_flush_sync() closes it.
 *
 * Never draw on the built-in screen (or touch the bus in any other way) while
 * the transaction is open: the bus lock is not recursive, so the board would
 * hang, and the TFT's chip-select is still active. Touch reads are fine: the
 * panel closes the transaction for them (Panel_Device::getTouchRaw).
 * ====================================================================== */
static constexpr uint16_t BUF_LINES = 80;   // 2 strips per full frame
static DMA_ATTR uint16_t buf1[DISPLAY_W * BUF_LINES];
static DMA_ATTR uint16_t buf2[DISPLAY_W * BUF_LINES];

void display_flush_sync() {
  while (tft.getStartCount()) tft.endWrite();   // waits for the DMA, deselects the TFT, frees the bus
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  if (panel_asleep || power_is_sleeping()) {
    lv_display_flush_ready(disp);
    return;
  }
  const uint32_t t0 = (uint32_t)esp_timer_get_time();
  const uint32_t w = lv_area_get_width(area);
  const uint32_t h = lv_area_get_height(area);
  lv_draw_sw_rgb565_swap(px_map, w * h);
  if (!tft.getStartCount()) tft.startWrite();
  tft.waitDMA();   // the previous strip (the other buffer) is out
  tft.pushImageDMA(area->x1, area->y1, w, h, reinterpret_cast<const lgfx::swap565_t *>(px_map));
  lv_display_flush_ready(disp);
  const uint32_t us = (uint32_t)esp_timer_get_time() - t0;
  flush_n++;
  flush_us_sum += us;
  if (us > flush_us_max) flush_us_max = us;
}

void display_flush_stats(uint32_t *count, uint32_t *avg_us, uint32_t *max_us) {
  if (count) *count = flush_n;
  if (avg_us) *avg_us = flush_n ? (uint32_t)(flush_us_sum / flush_n) : 0;
  if (max_us) *max_us = flush_us_max;
  flush_n = 0;
  flush_us_sum = 0;
  flush_us_max = 0;
}

/* ======================================================================
 * Touch for LVGL
 *
 *   IDLE     -> a good reading: CAND (candidate)
 *   CAND     -> a 2nd reading within TOUCH_SETTLE_PX: PRESSED at their average
 *               (10-20 ms). Further away: new candidate; the 3rd candidate in a
 *               row is pressed anyway (a fast swipe must still start).
 *   PRESSED  -> the point stays put (a key can't change under your finger)
 *               until the median of the last 3 readings is more than
 *               TOUCH_DEADZONE away: DRAG
 *   DRAG     -> follows; big steps at once, small ones halfway (calm, no lag)
 *   release  -> PEN high on TOUCH_RELEASE_PEN_POLLS polls (10-20 ms), or PEN
 *               low without a good reading for TOUCH_RELEASE_BOUNCE_MS, or (no
 *               PEN wire) TOUCH_RELEASE_MISSES missed readings. Until then the
 *               last good point is kept: never a reading from lifting the finger.
 * ====================================================================== */
enum TState : uint8_t { T_IDLE, T_CAND, T_PRESSED, T_DRAG };
static TState tstate = T_IDLE;
static int32_t out_x = 0, out_y = 0;          // what LVGL gets
static int32_t cand_x, cand_y;
static uint8_t cand_n = 0;
static int32_t hist_x[3], hist_y[3];          // last good readings while pressed
static uint8_t hist_n = 0;
static int32_t fx, fy;                        // drag filter, x256
static uint32_t last_good_ms = 0;
static uint8_t pen_high_polls = 0, miss_polls = 0;
static uint32_t touch_last_ms = 0;            // last good reading (0 = never)
static uint32_t last_poll_ms = 0;
static bool episode_pressed = false;

static bool cal_needed = false;               // no calibration saved yet
static bool cal_requested = false;            // a firm tap came in: calibrate in display_loop()
static lv_obj_t *cal_hint;                    // "tap to calibrate" on top of the app

/* "TOUCH RAW" / "TOUCH JITTER": run inside touch_cb for a while */
static uint32_t raw_until = 0, raw_next = 0;
struct Jitter {
  uint32_t until, n;
  double sx, sy, sxx, syy;                    // raw
  double px, py, pxx, pyy;                    // screen
  int32_t min_x, max_x, min_y, max_y;
};
static Jitter jit = {};

static int32_t median3(const int32_t *v) {
  const int32_t a = v[0], b = v[1], c = v[2];
  return LV_MAX(LV_MIN(a, b), LV_MIN(LV_MAX(a, b), c));
}

bool display_touch_busy() {
  if (panel_asleep || !touch_last_ms) return false;
  return tstate >= T_PRESSED || millis() - touch_last_ms < TOUCH_BUSY_MS;
}

static void jitter_add(const TouchRead &r, int32_t x, int32_t y) {
  if (!jit.until) return;
  if ((int32_t)(millis() - jit.until) >= 0) {
    if (jit.n < 10) {
      Serial.printf("# touch jitter: only %lu readings - hold the stylus still on the screen\n", (unsigned long)jit.n);
    } else {
      const double n = jit.n;
      const double mx = jit.sx / n, my = jit.sy / n, ax = jit.px / n, ay = jit.py / n;
      Serial.printf("# touch jitter: %lu readings, raw x %.0f sd %.1f p-p %ld, raw y %.0f sd %.1f p-p %ld, "
                    "screen x %.1f sd %.2f px, y %.1f sd %.2f px\n",
                    (unsigned long)jit.n, mx, sqrt(fmax(0, jit.sxx / n - mx * mx)), (long)(jit.max_x - jit.min_x), my,
                    sqrt(fmax(0, jit.syy / n - my * my)), (long)(jit.max_y - jit.min_y), ax,
                    sqrt(fmax(0, jit.pxx / n - ax * ax)), ay, sqrt(fmax(0, jit.pyy / n - ay * ay)));
    }
    jit.until = 0;
    return;
  }
  if (!r.valid) return;
  jit.n++;
  jit.sx += r.x;
  jit.sy += r.y;
  jit.sxx += (double)r.x * r.x;
  jit.syy += (double)r.y * r.y;
  jit.px += x;
  jit.py += y;
  jit.pxx += (double)x * x;
  jit.pyy += (double)y * y;
  jit.min_x = LV_MIN(jit.min_x, (int32_t)r.x);
  jit.max_x = LV_MAX(jit.max_x, (int32_t)r.x);
  jit.min_y = LV_MIN(jit.min_y, (int32_t)r.y);
  jit.max_y = LV_MAX(jit.max_y, (int32_t)r.y);
}

static void touch_press(int32_t x, int32_t y) {
  tstate = T_PRESSED;
  out_x = x;
  out_y = y;
  hist_n = 0;
  cand_n = 0;
  st.presses++;
  if (pen_episode && !episode_pressed) {
    episode_pressed = true;
    const uint32_t lat = (uint32_t)esp_timer_get_time() - pen_fall_us;
    if (lat < 2000000) {
      st.press_lat_sum += lat;
      st.press_lat_n++;
      if (lat > st.press_lat_max) st.press_lat_max = lat;
    }
  }
  if (touch_log) Serial.printf("# touch: PRESS x=%ld y=%ld (raw %u %u, z %u/%u)\n", (long)x, (long)y, XPT.last.x,
                               XPT.last.y, XPT.last.z_start, XPT.last.z_end);
}

static void touch_release(uint32_t now_ms) {
  tstate = T_IDLE;
  cand_n = 0;
  st.releases++;
  if (pen_episode) {
    const uint32_t rise = pen_rise_us;
    if (rise) {
      const uint32_t lat = (uint32_t)esp_timer_get_time() - rise;
      if (lat < 2000000) {
        st.rel_lat_sum += lat;
        st.rel_lat_n++;
        if (lat > st.rel_lat_max) st.rel_lat_max = lat;
      }
    }
    pen_episode = false;
    episode_pressed = false;
  }
  if (touch_log) Serial.printf("# touch: release at x=%ld y=%ld\n", (long)out_x, (long)out_y);
  (void)now_ms;
}

/* A touch that started (PEN fell) but never became a press, now over: lost
 * (long enough to be a real tap, e.g. the loop was busy) or just a blip. */
static void touch_episode_check(int pen) {
  if (!pen_isr_on || !pen_episode || tstate >= T_PRESSED || pen != 1) return;
  const uint32_t rise = pen_rise_us;
  const uint32_t end = rise ? rise : (uint32_t)esp_timer_get_time();
  const uint32_t dur = end - pen_fall_us;
  if (!episode_pressed) {
    if (dur >= TOUCH_LOST_TAP_US) {
      st.lost++;
      if (touch_log) Serial.printf("# touch: LOST tap (%lu ms touch, never pressed)\n", (unsigned long)(dur / 1000));
    } else {
      st.blips++;
    }
  }
  pen_episode = false;
  episode_pressed = false;
}

static void touch_cb(lv_indev_t *, lv_indev_data_t *data) {
  if (panel_asleep || power_is_sleeping()) {
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }

  const uint32_t now = millis();
  if (last_poll_ms) {
    const uint32_t gap = now - last_poll_ms;
    if (gap > st.max_gap_ms) st.max_gap_ms = gap;
  }
  last_poll_ms = now;
  st.polls++;

  if (wake_swallow_tap) {
    // Consume the tap that woke a sleeping screen until the finger lifts, so
    // waking a dark screen never accidentally clicks a UI button underneath.
    const int pen = pen_level();
    pen_episode = false;
    episode_pressed = false;
#if TOUCH_HAS_PEN
    if (pen == 1) {
      if (++wake_swallow_high >= TOUCH_RELEASE_PEN_POLLS) {
        wake_swallow_tap = false;
        wake_swallow_high = 0;
      }
    } else {
      wake_swallow_high = 0;
      power_note_activity(PowerWake::TOUCH);
    }
#else
    XPT.z_threshold = z_hold;
    uint16_t rx = 0, ry = 0;
    if (!tft.getTouchRaw(&rx, &ry)) {
      if (++wake_swallow_high >= TOUCH_RELEASE_MISSES) {
        wake_swallow_tap = false;
        wake_swallow_high = 0;
      }
    } else {
      wake_swallow_high = 0;
      power_note_activity(PowerWake::TOUCH);
    }
#endif
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }

  if (cal_needed) {
    // Uncalibrated touches would land in the wrong place: ignore them, and
    // start the calibration on the first firm tap (3 good readings in a row).
    static int hits = 0;
    XPT.z_threshold = z_on;
    uint16_t rx = 0, ry = 0;
    const bool hit = tft.getTouchRaw(&rx, &ry) > 0;
    if (hit) power_note_activity(PowerWake::TOUCH);
    hits = hit ? hits + 1 : 0;
    if (hits >= 3 && !cal_requested) {
      cal_requested = true;
      power_hold(POWER_HOLD_TOUCH_DIAG, true);
      Serial.println("# touch: tap seen - starting calibration");
    }
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }

  // PEN before the read: right after a read the chip needs a moment to pull it low again
  const int pen = pen_level();
  touch_episode_check(pen);

  XPT.z_threshold = tstate >= T_PRESSED ? z_hold : z_on;
  int32_t x = 0, y = 0;   // signed: a tap just outside the calibrated area can be negative
  const bool good = tft.getTouch(&x, &y) > 0;
  const TouchRead &r = XPT.last;
  if (good) {
    power_note_activity(PowerWake::TOUCH);
    x = LV_CLAMP(0, x, DISPLAY_W - 1);
    y = LV_CLAMP(0, y, DISPLAY_H - 1);
    last_good_ms = now;
    touch_last_ms = now ? now : 1;
    pen_high_polls = 0;
    miss_polls = 0;
  } else if (pen == 0 && tstate == T_IDLE) {
    st.pen_low_no_read++;   // PEN says touched, but no good reading: light touch, or a PEN/MISO problem
  }

  switch (tstate) {
    case T_IDLE:
      if (good) {
        cand_x = x;
        cand_y = y;
        cand_n = 1;
        tstate = T_CAND;
      }
      break;
    case T_CAND:
      if (good) {
        if (LV_ABS(x - cand_x) <= TOUCH_SETTLE_PX && LV_ABS(y - cand_y) <= TOUCH_SETTLE_PX) {
          touch_press((x + cand_x + 1) / 2, (y + cand_y + 1) / 2);
        } else if (++cand_n >= 3) {
          touch_press(x, y);
        } else {
          cand_x = x;
          cand_y = y;
        }
      } else if (pen != 0 || ++miss_polls >= TOUCH_RELEASE_MISSES) {
        tstate = T_IDLE;   // gone before it settled: nothing happened
        cand_n = 0;
        miss_polls = 0;
      }
      break;
    case T_PRESSED:
    case T_DRAG:
      if (good) {
        if (hist_n < 3) {
          hist_x[hist_n] = x;
          hist_y[hist_n] = y;
          hist_n++;
        } else {
          hist_x[0] = hist_x[1];
          hist_x[1] = hist_x[2];
          hist_x[2] = x;
          hist_y[0] = hist_y[1];
          hist_y[1] = hist_y[2];
          hist_y[2] = y;
        }
        if (tstate == T_PRESSED) {
          if (hist_n == 3) {
            const int32_t mx = median3(hist_x), my = median3(hist_y);
            if (LV_ABS(mx - out_x) > TOUCH_DEADZONE || LV_ABS(my - out_y) > TOUCH_DEADZONE) {
              tstate = T_DRAG;
              out_x = mx;
              out_y = my;
              fx = mx * 256;
              fy = my * 256;
            }
          }
        } else {
          const int32_t d = LV_MAX(LV_ABS(x - out_x), LV_ABS(y - out_y));
          if (d > TOUCH_DEADZONE) {
            fx = x * 256;
            fy = y * 256;
          } else {
            fx += (x * 256 - fx) / 2;
            fy += (y * 256 - fy) / 2;
          }
          out_x = (fx + 128) / 256;
          out_y = (fy + 128) / 256;
        }
      } else {
#if TOUCH_HAS_PEN
        if (pen == 1) {
          if (++pen_high_polls >= TOUCH_RELEASE_PEN_POLLS) touch_release(now);
        } else {
          pen_high_polls = 0;
          if (now - last_good_ms >= TOUCH_RELEASE_BOUNCE_MS) touch_release(now);
        }
#else
        if (++miss_polls >= TOUCH_RELEASE_MISSES) {
          miss_polls = 0;
          touch_release(now);
        }
#endif
      }
      break;
  }

  data->state = tstate >= T_PRESSED ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  data->point.x = out_x;
  data->point.y = out_y;

  // diagnostics
  jitter_add(r, x, y);
  if (raw_until) {
    if ((int32_t)(now - raw_until) >= 0) {
      raw_until = 0;
      Serial.println("# touch raw: end");
    } else if ((int32_t)(now - raw_next) >= 0) {
      raw_next = now + 50;
      if (!r.read) Serial.printf("# touch raw: PEN=%d not read\n", pen);
      else
        Serial.printf("# touch raw: PEN=%d %s x=%u y=%u z=%u/%u (on %u hold %u) spread=%u/%u z1=%u z2=%u bad=%u "
                      "-> %ld,%ld %s\n",
                      pen, r.valid ? "ok " : "rej", r.x, r.y, r.z_start, r.z_end, z_on, z_hold, r.spread_x, r.spread_y,
                      r.z1, r.z2, r.bad_bits, (long)x, (long)y,
                      tstate == T_DRAG ? "DRAG" : tstate == T_PRESSED ? "PRESSED" : tstate == T_CAND ? "cand" : "idle");
    }
  }
  if (touch_log && tstate == T_DRAG) {
    static uint32_t logged_at = 0;
    if (now - logged_at >= 100) {
      logged_at = now;
      Serial.printf("# touch: move x=%ld y=%ld\n", (long)out_x, (long)out_y);
    }
  }
}

/* ======================================================================
 * Calibration: 5 crosses, a straight-line (affine) fit, stored in the
 * LovyanGFX format (raw values at the 4 corner pixels), so the saved
 * calibrations of older firmware still work and vice versa.
 * ====================================================================== */
static bool solve3(const double m[3][3], const double b[3], double out[3]) {
  const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
                     m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                     m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
  if (fabs(det) < 1e-6) return false;
  for (int c = 0; c < 3; c++) {
    double t[3][3];
    memcpy(t, m, sizeof(t));
    for (int r = 0; r < 3; r++) t[r][c] = b[r];
    out[c] = (t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1]) - t[0][1] * (t[1][0] * t[2][2] - t[1][2] * t[2][0]) +
              t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0])) /
             det;
  }
  return true;
}

/* screen = A * raw: sx = a0*rx + a1*ry + a2, sy = a3*rx + a4*ry + a5 (least squares) */
static bool fit_affine(const int32_t *rx, const int32_t *ry, const int32_t *sx, const int32_t *sy, int n, double a[6]) {
  double m[3][3] = {}, bx[3] = {}, by[3] = {};
  for (int i = 0; i < n; i++) {
    const double v[3] = {(double)rx[i], (double)ry[i], 1.0};
    for (int j = 0; j < 3; j++) {
      for (int k = 0; k < 3; k++) m[j][k] += v[j] * v[k];
      bx[j] += v[j] * sx[i];
      by[j] += v[j] * sy[i];
    }
  }
  return solve3(m, bx, a) && solve3(m, by, a + 3);
}

/* raw x and y spans of a stored calibration (LovyanGFX corner format) */
static bool cal_plausible(const uint16_t cal[8]) {
  uint16_t lo_x = 4095, hi_x = 0, lo_y = 4095, hi_y = 0;
  for (int i = 0; i < 4; i++) {
    lo_x = LV_MIN(lo_x, cal[i * 2]);
    hi_x = LV_MAX(hi_x, cal[i * 2]);
    lo_y = LV_MIN(lo_y, cal[i * 2 + 1]);
    hi_y = LV_MAX(hi_y, cal[i * 2 + 1]);
  }
  return hi_x - lo_x >= TOUCH_CAL_MIN_SPAN && hi_y - lo_y >= TOUCH_CAL_MIN_SPAN;
}

static void draw_cross(int32_t x, int32_t y, uint32_t color) {
  tft.drawFastHLine(x - 7, y, 15, color);
  tft.drawFastVLine(x, y - 7, 15, color);
  tft.drawCircle(x, y, 4, color);
}

/* Waits for a steady press (80 ms), averages 16 readings, waits for the release. */
static void cal_read_point(int32_t *rx, int32_t *ry) {
  XPT.z_threshold = z_on;
  lgfx::touch_point_t tp;
  for (;;) {
    int n = 0;
    int32_t px = -1000, py = -1000;
    while (n < 8) {
      delay(10);
      if (!tft.getTouchRaw(&tp, 1)) {
        n = 0;
        continue;
      }
      if (n && (LV_ABS(tp.x - px) > 24 || LV_ABS(tp.y - py) > 24)) n = 0;
      px = tp.x;
      py = tp.y;
      n++;
    }
    int good = 0, tries = 0;
    int32_t ax = 0, ay = 0;
    while (good < 16 && tries < 48) {
      delay(4);
      tries++;
      if (!tft.getTouchRaw(&tp, 1)) continue;
      if (LV_ABS(tp.x - px) > 32 || LV_ABS(tp.y - py) > 32) continue;
      ax += tp.x;
      ay += tp.y;
      good++;
    }
    if (good >= 12) {
      *rx = (ax + good / 2) / good;
      *ry = (ay + good / 2) / good;
      break;
    }
  }
  uint32_t free_since = millis();   // released: 150 ms without contact
  while (millis() - free_since < 150) {
    delay(10);
    if (tft.getTouchRaw(&tp, 1) || pen_level() == 0) free_since = millis();
  }
}

static void cal_message(const char *l1, const char *l2) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(middle_center);
  tft.setFont(&fonts::Font0);
  tft.drawString(l1, DISPLAY_W / 2, DISPLAY_H / 2 - 6);
  if (l2) tft.drawString(l2, DISPLAY_W / 2, DISPLAY_H / 2 + 6);
}

/* Runs the 5-cross calibration; fills cal[8] (LovyanGFX corner format). */
static void run_calibration(uint16_t cal[8]) {
  const int32_t W = DISPLAY_W, H = DISPLAY_H, I = TOUCH_CAL_INSET;
  const int32_t sx[5] = {I, W - 1 - I, I, W - 1 - I, W / 2};
  const int32_t sy[5] = {I, I, H - 1 - I, H - 1 - I, H / 2};
  int32_t rx[5], ry[5];
  double a[6];
  bool have_fit = false;
  for (int attempt = 1; attempt <= 3; attempt++) {
    cal_message("Tik precies op", "elk kruisje");
    delay(900);
    tft.fillScreen(TFT_BLACK);
    for (int i = 0; i < 5; i++) {
      draw_cross(sx[i], sy[i], TFT_WHITE);
      char n[8];
      snprintf(n, sizeof(n), "%d/5", i + 1);
      tft.setTextDatum(middle_center);
      tft.drawString(n, W / 2, i == 4 ? H / 2 + 22 : H / 2);
      cal_read_point(&rx[i], &ry[i]);
      draw_cross(sx[i], sy[i], TFT_DARKGREY);
      tft.fillRect(W / 2 - 12, (i == 4 ? H / 2 + 22 : H / 2) - 5, 24, 10, TFT_BLACK);
      Serial.printf("# touch: cal cross %d at %ld,%ld = raw %ld %ld\n", i + 1, (long)sx[i], (long)sy[i], (long)rx[i],
                    (long)ry[i]);
    }
    int32_t lo_x = 4095, hi_x = 0, lo_y = 4095, hi_y = 0;
    for (int i = 0; i < 4; i++) {
      lo_x = LV_MIN(lo_x, rx[i]);
      hi_x = LV_MAX(hi_x, rx[i]);
      lo_y = LV_MIN(lo_y, ry[i]);
      hi_y = LV_MAX(hi_y, ry[i]);
    }
    // the inset crosses span ~80% of the film
    const bool span_ok = hi_x - lo_x >= TOUCH_CAL_MIN_SPAN * 8 / 10 && hi_y - lo_y >= TOUCH_CAL_MIN_SPAN * 8 / 10;
    double c[6];
    if (!span_ok || !fit_affine(rx, ry, sx, sy, 4, c)) {
      Serial.println("# touch: cal - crosses too close together, again");
      cal_message("Niet goed geraakt", "nog een keer");
      delay(1200);
      continue;
    }
    // check: the middle cross predicted from the 4 corners
    const double ex = c[0] * rx[4] + c[1] * ry[4] + c[2] - sx[4];
    const double ey = c[3] * rx[4] + c[4] * ry[4] + c[5] - sy[4];
    const double err = sqrt(ex * ex + ey * ey);
    Serial.printf("# touch: cal attempt %d - middle cross off by %.1f px\n", attempt, err);
    have_fit = fit_affine(rx, ry, sx, sy, 5, a);
    if (have_fit && (err <= TOUCH_CAL_MAX_ERR || attempt == 3)) {
      if (err > TOUCH_CAL_MAX_ERR) Serial.println("# touch: cal - not very precise, kept anyway (TOUCH CAL to retry)");
      break;
    }
    cal_message("Niet precies", "nog een keer");
    delay(1200);
  }
  if (!have_fit) {   // three bad attempts: a plain corner mapping
    const uint16_t fallback[8] = {300, 300, 300, 3900, 3900, 300, 3900, 3900};
    memcpy(cal, fallback, sizeof(fallback));
    return;
  }
  // raw values at the corner pixels: invert the fit (screen -> raw)
  const double det = a[0] * a[4] - a[1] * a[3];
  for (int i = 0; i < 4; i++) {
    const double tx = (i & 2) ? W - 1 : 0, ty = (i & 1) ? H - 1 : 0;
    const double u = tx - a[2], v = ty - a[5];
    const double cx = (a[4] * u - a[1] * v) / det, cy = (-a[3] * u + a[0] * v) / det;
    cal[i * 2] = (uint16_t)LV_CLAMP(0, (int32_t)lround(cx), 4095);
    cal[i * 2 + 1] = (uint16_t)LV_CLAMP(0, (int32_t)lround(cy), 4095);
  }
}

static void calibrate(bool force) {
  /* force = false: use the saved calibration, or mark it as needed.
   * force = true:  run the calibration now (blocks until all 5 crosses are tapped). */
  uint16_t cal[8];
  Preferences p;
  p.begin("touchcal", false);
  bool saved = !force && p.getBytesLength("cal") == sizeof(cal);
  if (saved) {
    p.getBytes("cal", cal, sizeof(cal));
    if (!cal_plausible(cal)) {
      Serial.println("# touch: saved calibration looks wrong - tap the screen to calibrate again");
      saved = false;
    }
  }
  if (!saved) {
    display_flush_sync();
    if (!force) {
      // No calibration yet: don't wait here (a board without a touch screen
      // would hang). The board starts normally; the first firm tap on the
      // touch screen starts the calibration (see touch_cb / display_loop).
      cal_needed = true;
      p.end();
      Serial.println("# touch: no calibration yet - tap the touch screen to calibrate");
      return;
    }
    run_calibration(cal);
    p.putBytes("cal", cal, sizeof(cal));
    Serial.printf("# touch: calibration saved, raw corners %u,%u %u,%u %u,%u %u,%u\n", cal[0], cal[1], cal[2], cal[3],
                  cal[4], cal[5], cal[6], cal[7]);
  }
  p.end();
  if (saved && touch_log)
    Serial.printf("# touch: using saved calibration %u,%u %u,%u %u,%u %u,%u\n", cal[0], cal[1], cal[2], cal[3], cal[4],
                  cal[5], cal[6], cal[7]);
  tft.setTouchCalibrate(cal);
  if (!saved) tft.fillScreen(TFT_BLACK);
}

static void pen_isr_begin() {
#if TOUCH_HAS_PEN
  gpio_set_intr_type((gpio_num_t)PIN_TOUCH_IRQ, GPIO_INTR_ANYEDGE);
  const esp_err_t e = gpio_install_isr_service(0);   // Arduino's attachInterrupt accepts an installed service
  if ((e == ESP_OK || e == ESP_ERR_INVALID_STATE) &&
      gpio_isr_handler_add((gpio_num_t)PIN_TOUCH_IRQ, pen_isr, nullptr) == ESP_OK) {
    gpio_intr_enable((gpio_num_t)PIN_TOUCH_IRQ);
    pen_isr_on = true;
  }
  Serial.printf("# touch: PEN %d with pull-up, edge timing %s, idle level %d\n", PIN_TOUCH_IRQ,
                pen_isr_on ? "on" : "FAILED", pen_level());
#else
  Serial.println("# touch: TOUCH_NO_IRQ - PEN wire not used");
#endif
}

void display_init() {
  tft.init();   // also starts the touch chip (pull-up on PEN)
  touch_started = true;
  tft.setRotation(0);  // portrait 128x160
  user_brightness = 200;
  current_brightness = 200;
  panel_asleep = false;
  wake_bl_at_ms = 0;
  tft.setBrightness(user_brightness);
  tft.fillScreen(TFT_BLACK);
  pen_isr_begin();

#if defined(BOARD_HELTEC_TRACKER) && BUILTIN_STATUS
  builtin.attach(tft.bus());   // second screen on the same bus
  builtin_ok = builtin.init();
  builtin_init_epoch = power_vext_epoch();
  if (builtin_ok) {
    builtin.setRotation(BUILTIN_ROTATION);
    if (!power_builtin_enabled()) {
      builtin.setBrightness(0);
      builtin.startWrite();
      builtin.writeCommand(0x28);   // DISPOFF
      builtin.endWrite();
      builtin.sleep();              // SLPIN
      builtin_asleep = true;
    } else {
      builtin_asleep = false;
      builtin.setBrightness(180);
      // a white frame on the outermost pixels: shows at once if the offsets are right
      builtin.fillScreen(TFT_BLACK);
      builtin.drawRect(0, 0, builtin.width(), builtin.height(), TFT_WHITE);
      builtin.setTextColor(TFT_WHITE);
      // why did the board (re)start? "panic"/"watchdog" = it crashed before
      static const char *const REASONS[] = {"?", "aan", "extern", "software", "PANIC", "INT WATCHDOG",
                                            "TASK WATCHDOG", "WATCHDOG", "deepsleep", "brownout", "sdio",
                                            "usb", "jtag", "efuse", "glitch", "lockup"};
      const int r = (int)esp_reset_reason();
      char buf[40];
      snprintf(buf, sizeof(buf), "start: %s (%d)", r >= 0 && r <= 15 ? REASONS[r] : "?", r);
      builtin.drawString(buf, 4, 4);
    }
  }
  display_builtin_step("0 schermen ok");
  Serial.printf("# display: built-in status screen %s\n",
                !builtin_ok ? "FAILED" : builtin_asleep ? "off (power mode)" : "on");
#endif

  calibrate(false);   // never waits: without a calibration the first tap starts it
  display_builtin_step("0b touch ok, lvgl...");

  lv_display_t *disp = lv_display_create(DISPLAY_W, DISPLAY_H);
  lv_display_set_flush_cb(disp, flush_cb);
  lv_display_set_buffers(disp, buf1, buf2, sizeof(buf1), LV_DISPLAY_RENDER_MODE_PARTIAL);

  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touch_cb);
  lv_timer_set_period(lv_indev_get_read_timer(indev), TOUCH_POLL_MS);
  lv_indev_set_scroll_limit(indev, 12);        // resistive wobble must not turn a tap into a scroll
  lv_indev_set_long_press_time(indev, 600);    // a firm resistive tap often lasts 300-400 ms
  indev->long_press_repeat_time = 120;         // backspace held down

  st.since_ms = millis();

  if (cal_needed) {   // tell the user why taps do nothing yet
    cal_hint = lv_label_create(lv_layer_top());
    lv_label_set_text(cal_hint, "Tik op het scherm om\nde touch te kalibreren");
    lv_obj_set_style_text_font(cal_hint, &lv_font_montserrat_8, 0);
    lv_obj_set_style_text_color(cal_hint, lv_color_white(), 0);
    lv_obj_set_style_text_align(cal_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(cal_hint, lv_color_hex(0x133253), 0);
    lv_obj_set_style_bg_opa(cal_hint, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(cal_hint, 4, 0);
    lv_obj_set_style_radius(cal_hint, 6, 0);
    lv_obj_align(cal_hint, LV_ALIGN_BOTTOM_MID, 0, -4);
  }
}

void display_set_brightness(uint8_t level) {
  user_brightness = level;
  if (!panel_asleep && !wake_bl_at_ms && power_state() == PowerState::ACTIVE) {
    current_brightness = level;
    tft.setBrightness(level);
  }
}

bool display_is_asleep() { return panel_asleep; }

void display_poll_wake() {
  if (!touch_started) return;
#if TOUCH_HAS_PEN
  if (pen_wake_irq || (panel_asleep && pen_level() == 0)) {
    pen_wake_irq = false;
    if (panel_asleep) {
      wake_swallow_tap = true;
      wake_swallow_high = 0;
      pen_episode = false;
      episode_pressed = false;
    }
    power_note_activity(PowerWake::TOUCH);   // restores VEXT + SPI3 before any SPI access
  }
#else
  if (panel_asleep && power_vext_on()) {
    static uint32_t next_poll = 0;
    const uint32_t now = millis();
    if ((int32_t)(now - next_poll) >= 0) {
      next_poll = now + 100;
      XPT.z_threshold = z_on;
      uint16_t rx = 0, ry = 0;
      if (tft.getTouchRaw(&rx, &ry)) {
        wake_swallow_tap = true;
        wake_swallow_high = 0;
        power_note_activity(PowerWake::TOUCH);
      }
    }
  }
#endif
}

bool display_prepare_light_sleep() {
  if (!touch_started) return true;   // env without touch screen (heltec_tracker_builtin)
  if (!panel_asleep || cal_requested) return false;
#if defined(BOARD_HELTEC_TRACKER) && BUILTIN_STATUS
  if (builtin_ok && !builtin_asleep) return false;
#endif
  if (tft.getStartCount() || tft.dmaBusy()) display_flush_sync();
  lgfx::gpio_hi(PIN_TFT_CS);
  lgfx::gpio_hi(PIN_TOUCH_CS);
  if (current_brightness != 0) return false;
#if TOUCH_HAS_PEN
  if (pen_reading || pen_wake_irq || pen_level() == 0) return false;
  // Disable edge ISR BEFORE enabling LOW_LEVEL wakeup to avoid a level-IRQ storm on wake.
  gpio_intr_disable((gpio_num_t)PIN_TOUCH_IRQ);
  gpio_pullup_en((gpio_num_t)PIN_TOUCH_IRQ);
  if (gpio_wakeup_enable((gpio_num_t)PIN_TOUCH_IRQ, GPIO_INTR_LOW_LEVEL) != ESP_OK) {
    gpio_set_intr_type((gpio_num_t)PIN_TOUCH_IRQ, GPIO_INTR_ANYEDGE);
    if (pen_isr_on) gpio_intr_enable((gpio_num_t)PIN_TOUCH_IRQ);
    return false;
  }
  light_sleep_armed = true;
#endif
  return true;
}

bool display_resume_from_light_sleep() {
  if (!touch_started) return false;
#if TOUCH_HAS_PEN
  if (light_sleep_armed) {
    gpio_wakeup_disable((gpio_num_t)PIN_TOUCH_IRQ);
    gpio_set_intr_type((gpio_num_t)PIN_TOUCH_IRQ, GPIO_INTR_ANYEDGE);
    if (pen_isr_on) gpio_intr_enable((gpio_num_t)PIN_TOUCH_IRQ);
    light_sleep_armed = false;
  }
  if (pen_level() == 0) {
    pen_wake_irq = false;
    wake_swallow_tap = true;
    wake_swallow_high = 0;
    pen_episode = false;
    episode_pressed = false;
    return true;
  }
#endif
  return false;
}

static void display_sync_power() {
  if (!touch_started) return;
  const uint32_t now = millis();
  if (power_is_sleeping()) {
    if (!panel_asleep) {
      display_flush_sync();
      current_brightness = 0;
      wake_bl_at_ms = 0;
      tft.setBrightness(0);
      tft.startWrite();
      tft.writeCommand(0x28);   // DISPOFF
      tft.endWrite();
      tft.sleep();              // SLPIN + BL 0
      display_flush_sync();     // ensure CS high and bus released
      panel_asleep = true;
      tstate = T_IDLE;
      cand_n = 0;
      pen_high_polls = 0;
      miss_polls = 0;
    }
    builtin_sync_power();
    return;
  }

  // Awake (ACTIVE or DIM): VEXT and SPI3 pins are guaranteed active here.
  if (panel_asleep) {
    panel_asleep = false;
    last_poll_ms = 0;   // exclude sleep duration from TOUCH STAT max_gap_ms
    tft.panel()->setSleep(false);   // SLPOUT (keep backlight 0 during 120 ms charge-pump settle)
    delay(5);                       // ST7735S §10.1.11: >=5 ms before next SPI command/RAMWR
    current_brightness = 0;
    wake_bl_at_ms = (millis() + 120) | 1;
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
  }

  const uint8_t target = (power_state() == PowerState::DIM)
                             ? LV_MIN(user_brightness, power_dim_brightness())
                             : user_brightness;

  if (wake_bl_at_ms) {
    if ((int32_t)(now - wake_bl_at_ms) >= 0) {
      wake_bl_at_ms = 0;
      display_flush_sync();
      tft.startWrite();
      tft.writeCommand(0x29);   // DISPON
      tft.endWrite();
      current_brightness = target;
      tft.setBrightness(current_brightness);
    }
  } else if (target > current_brightness) {
    // Brighten immediately on activity so waking from DIM feels instant
    current_brightness = target;
    tft.setBrightness(current_brightness);
  } else if (target < current_brightness) {
    // Smooth fade down when entering DIM (~350 ms)
    if ((int32_t)(now - dim_step_ms) >= 0) {
      dim_step_ms = now + 15;
      current_brightness = (current_brightness - target > 8) ? (uint8_t)(current_brightness - 8) : target;
      tft.setBrightness(current_brightness);
    }
  }

  builtin_sync_power();
}

void display_loop() {
  display_sync_power();
  power_hold(POWER_HOLD_TOUCH_DIAG, raw_until != 0 || jit.until != 0 || cal_requested);
  if (panel_asleep) return;   // never touch SPI while sleeping (VEXT/SPI3 may be parked)

  // the last strip has gone out: let go of the bus and deselect the TFT
  if (tft.getStartCount() && !tft.dmaBusy()) tft.endWrite();
  if (!cal_requested) return;
  // wait until the finger is off the screen, then calibrate (blocking; the user is there)
  display_flush_sync();
  XPT.z_threshold = z_hold;
  uint16_t x, y;
  uint32_t free_since = millis();
  while (millis() - free_since < 200) {
    delay(10);
    if (tft.getTouchRaw(&x, &y) || pen_level() == 0) free_since = millis();
  }
  if (cal_hint) {
    lv_obj_delete(cal_hint);
    cal_hint = nullptr;
  }
  calibrate(true);
  cal_needed = false;
  cal_requested = false;
  power_hold(POWER_HOLD_TOUCH_DIAG, raw_until != 0 || jit.until != 0);
  tstate = T_IDLE;
  pen_episode = false;
  lv_obj_invalidate(lv_screen_active());   // draw the app again over the calibration screen
  lv_obj_invalidate(lv_layer_top());
}

void display_forget_calibration() {
  Preferences p;
  p.begin("touchcal", false);
  p.clear();
  p.end();
}

/* ======================================================================
 * Serial commands
 * ====================================================================== */
static void print_stat() {
  const uint32_t secs = LV_MAX(1u, (millis() - st.since_ms) / 1000);
  Serial.printf("# touch stat (%lus): polls %lu, longest gap %lu ms (want ~%d)\n", (unsigned long)secs,
                (unsigned long)st.polls, (unsigned long)st.max_gap_ms, TOUCH_POLL_MS);
  Serial.printf("# touch stat: reads %lu (avg %lu us, max %lu us), good %lu, rejected: pressure %lu, range %lu, "
                "spread %lu; SPI bit errors %lu\n",
                (unsigned long)st.reads, (unsigned long)(st.reads ? st.read_us_sum / st.reads : 0),
                (unsigned long)st.read_us_max, (unsigned long)st.valid, (unsigned long)st.rej_z,
                (unsigned long)st.rej_range, (unsigned long)st.rej_spread, (unsigned long)st.spi_err);
  Serial.printf("# touch stat: presses %lu, releases %lu, LOST taps %lu, blips %lu, PEN low without reading %lu polls\n",
                (unsigned long)st.presses, (unsigned long)st.releases, (unsigned long)st.lost,
                (unsigned long)st.blips, (unsigned long)st.pen_low_no_read);
  if (pen_isr_on)
    Serial.printf("# touch stat: press latency avg %lu max %lu ms (PEN down -> pressed), release latency avg %lu max "
                  "%lu ms (PEN up -> released)\n",
                  (unsigned long)(st.press_lat_n ? st.press_lat_sum / st.press_lat_n / 1000 : 0),
                  (unsigned long)(st.press_lat_max / 1000),
                  (unsigned long)(st.rel_lat_n ? st.rel_lat_sum / st.rel_lat_n / 1000 : 0),
                  (unsigned long)(st.rel_lat_max / 1000));
  Serial.printf("# touch stat: PEN now %d, pressure on %u hold %u, SPI %d Hz, screen flushes %lu (avg %lu us, max %lu "
                "us)\n",
                pen_level(), z_on, z_hold, TOUCH_SPI_FREQ, (unsigned long)flush_n,
                (unsigned long)(flush_n ? flush_us_sum / flush_n : 0), (unsigned long)flush_us_max);
  memset(&st, 0, sizeof(st));
  st.since_ms = millis();
}

static void stats_line(const char *name, const uint16_t *v, int n, uint32_t bad) {
  double s = 0, ss = 0;
  uint16_t lo = 4095, hi = 0;
  for (int i = 0; i < n; i++) {
    s += v[i];
    ss += (double)v[i] * v[i];
    lo = LV_MIN(lo, v[i]);
    hi = LV_MAX(hi, v[i]);
  }
  const double m = s / n;
  const char *verdict = (hi == 0) ? "ALL 0 - MISO stuck low / no chip?"
                        : (lo == 4095) ? "ALL 4095 - MISO floating / stuck high?"
                        : bad ? "BIT ERRORS - check MISO/CLK wiring"
                              : "ok";
  Serial.printf("# touch spi: %-5s mean %.0f sd %.1f min %u max %u, bad words %lu -> %s\n", name, m,
                sqrt(fmax(0, ss / n - m * m)), lo, hi, (unsigned long)bad, verdict);
}

static void spi_test() {
  display_flush_sync();   // the bus must be free: we talk to the chip directly here
  static uint16_t v[200];
  const struct { const char *name; uint8_t cmd; } ch[] = {{"TEMP0", 0x87}, {"VBAT", 0xA7}, {"AUX", 0xE7}};
  uint32_t dummy = 0;
  XPT.aux_read(0x87, v, 18, &dummy);   // warm up the internal reference
  for (auto &c : ch) {
    uint32_t bad = 0;
    XPT.aux_read(c.cmd, v, 200, &bad);
    stats_line(c.name, v, 200, bad);
  }
  Serial.printf("# touch spi: bit errors in normal touch reads since TOUCH STAT: %lu of %lu\n",
                (unsigned long)st.spi_err, (unsigned long)st.reads);
}

bool display_serial_cmd(const char *line) {
  if (strncmp(line, "TOUCH", 5) != 0) return false;
  if (!touch_started) {
    Serial.println("ERR no touch screen in this build");
    return true;
  }
  const char *arg = line + 5;
  while (*arg == ' ') arg++;
  unsigned a = 0, b = 0;
  if (!strcmp(arg, "STAT")) {
    print_stat();
  } else if (!strcmp(arg, "LOG on") || !strcmp(arg, "LOG off")) {
    touch_log = !strcmp(arg, "LOG on");
    Serial.printf("# touch: log %s\n", touch_log ? "on" : "off");
  } else if (!strcmp(arg, "RAW")) {
    raw_until = millis() + 5000;
    raw_next = 0;
#ifndef DISPLAY_TEST
    power_hold(POWER_HOLD_TOUCH_DIAG, true);
    power_note_activity(PowerWake::UI);
#endif
    Serial.println("# touch raw: 5 s, press lightly and firmly in a few places");
  } else if (!strcmp(arg, "JITTER")) {
    memset(&jit, 0, sizeof(jit));
    jit.min_x = jit.min_y = 4095;
    jit.until = millis() + 3000;
#ifndef DISPLAY_TEST
    power_hold(POWER_HOLD_TOUCH_DIAG, true);
    power_note_activity(PowerWake::UI);
#endif
    Serial.println("# touch jitter: hold the stylus still on the screen for 3 s");
  } else if (!strcmp(arg, "SPI")) {
#ifndef DISPLAY_TEST
    power_note_activity(PowerWake::UI);
#endif
    spi_test();
  } else if (sscanf(arg, "Z %u %u", &a, &b) == 2) {
    if (a < 20 || a > 4000 || b < 10 || b > a) {
      Serial.println("ERR TOUCH Z <on 20..4000> <hold 10..on>");
    } else {
      z_on = a;
      z_hold = b;
      Serial.printf("# touch: pressure on %u hold %u\n", z_on, z_hold);
    }
  } else if (!strcmp(arg, "CAL")) {
    cal_requested = true;
#ifndef DISPLAY_TEST
    power_hold(POWER_HOLD_TOUCH_DIAG, true);
    power_note_activity(PowerWake::UI);
#endif
    Serial.println("# touch: calibration starts once nothing touches the screen");
  } else {
    Serial.println("# touch commands: TOUCH STAT | TOUCH LOG on|off | TOUCH RAW | TOUCH JITTER | TOUCH SPI | "
                   "TOUCH Z <on> <hold> | TOUCH CAL");
  }
  return true;
}

/* ======================================================================
 * Screen test (env heltec_tracker_display_test): no LVGL, no LoRa.
 *   1. colours (red, green, blue, black: 1.5 s each): is the panel alive?
 *   2. 9 crosses: tap each - shows how far off the calibration is (px)
 *   3. drawing: lines follow the stylus; the top line shows PEN, pressure,
 *      readings per second and the time from touching to the first dot.
 *      "wis" (top right) clears.
 * Serial: the TOUCH commands work here too.
 * ====================================================================== */
enum TestPhase : uint8_t { TP_COLOURS, TP_ACCURACY, TP_DRAW };
static TestPhase tphase = TP_COLOURS;
static bool test_cal = false;

void display_test_begin() {
  Serial.printf("# test: CLK %d MOSI %d MISO %d CS1 %d DC %d RES %d BLK %d CS2 %d PEN %d, SPI %d Hz, touch %d Hz\n",
                PIN_TFT_CLK, PIN_TFT_MOSI, PIN_TFT_MISO, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST, PIN_TFT_BL,
                PIN_TOUCH_CS, PIN_TOUCH_IRQ, TFT_SPI_FREQ, TOUCH_SPI_FREQ);
  const bool ok = tft.init();
  touch_started = true;
  Serial.printf("# test: tft.init() %s\n", ok ? "ok" : "FAILED");
  tft.setRotation(0);
  tft.setBrightness(200);
  pen_isr_begin();
  uint16_t cal[8];
  Preferences p;
  p.begin("touchcal", true);
  test_cal = p.getBytesLength("cal") == sizeof(cal) && p.getBytes("cal", cal, sizeof(cal)) == sizeof(cal) &&
             cal_plausible(cal);
  p.end();
  if (test_cal) tft.setTouchCalibrate(cal);
  Serial.printf("# test: touch calibration %s\n", test_cal ? "loaded" : "missing - raw mapping, no accuracy test");
  st.since_ms = millis();
}

static void test_serial() {
  static char buf[64];
  static size_t n = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      buf[n] = 0;
      n = 0;
      if (buf[0] && !display_serial_cmd(buf)) Serial.println("# test: only TOUCH ... commands here");
    } else if (n < sizeof(buf) - 1) {
      buf[n++] = c;
    }
  }
}

/* one test reading in screen coordinates: true = touched */
static bool test_read(int32_t *x, int32_t *y) {
  XPT.z_threshold = z_on;
  if (test_cal) {
    if (!tft.getTouch(x, y)) return false;
  } else {
    uint16_t rx, ry;
    if (!tft.getTouchRaw(&rx, &ry)) return false;
    *x = map(rx, 300, 3900, 0, DISPLAY_W);
    *y = map(ry, 300, 3900, 0, DISPLAY_H);
  }
  *x = LV_CLAMP(0, *x, DISPLAY_W - 1);
  *y = LV_CLAMP(0, *y, DISPLAY_H - 1);
  return true;
}

void display_test_loop() {
  test_serial();
  const uint32_t now = millis();
  static uint32_t next = 0;

  if (tphase == TP_COLOURS) {
    static const uint32_t colors[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_BLACK};
    static const char *names[] = {"ROOD", "GROEN", "BLAUW", "ZWART"};
    static int i = 0;
    if ((int32_t)(now - next) >= 0) {
      if (i == 4) {
        tphase = test_cal ? TP_ACCURACY : TP_DRAW;
        next = 0;
        tft.fillScreen(TFT_BLACK);
        return;
      }
      next = now + 1500;
      tft.fillScreen(colors[i]);
      tft.setTextColor(TFT_WHITE);
      tft.setTextDatum(middle_center);
      tft.setFont(&fonts::Font2);
      tft.drawString(names[i], DISPLAY_W / 2, DISPLAY_H / 2);
      Serial.printf("# test: scherm %s\n", names[i]);
      i++;
    }
    delay(10);
    return;
  }

  if (tphase == TP_ACCURACY) {
    static const int32_t TX[3] = {16, DISPLAY_W / 2, DISPLAY_W - 17};
    static const int32_t TY[3] = {16, DISPLAY_H / 2, DISPLAY_H - 17};
    static int k = -1;              // target, -1 = not drawn yet
    static int n = 0;               // steady readings on the current target
    static int32_t ax, ay, lx, ly;
    static bool wait_release = false;
    static float err_sum = 0, err_max = 0;
    if (k < 0) {
      k = 0;
      tft.fillScreen(TFT_BLACK);
      tft.setTextDatum(middle_center);
      tft.setFont(&fonts::Font0);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawString("Tik elk kruisje", DISPLAY_W / 2, DISPLAY_H / 2 + 14);
      draw_cross(TX[0], TY[0], TFT_WHITE);
    }
    int32_t x, y;
    const bool t = test_read(&x, &y);
    if (wait_release) {
      if (!t && pen_level() != 0) {
        if (++n >= 5) {   // 50 ms free
          wait_release = false;
          n = 0;
          if (++k == 9) {
            Serial.printf("# test: accuracy - average %.1f px, worst %.1f px%s\n", err_sum / 9, err_max,
                          err_max > 4 ? " -> calibrate again (TOUCH CAL in the app firmware, or hold the button 10 s)"
                                      : "");
            char s[32];
            snprintf(s, sizeof(s), "gem %.1f max %.1f px", err_sum / 9, err_max);
            tft.fillScreen(TFT_BLACK);
            tft.drawString(s, DISPLAY_W / 2, DISPLAY_H / 2);
            delay(2500);
            tphase = TP_DRAW;
            next = 0;
            return;
          }
          draw_cross(TX[k % 3], TY[k / 3], TFT_WHITE);
        }
      } else {
        n = 0;
      }
    } else if (t) {
      if (n && (LV_ABS(x - lx) > 4 || LV_ABS(y - ly) > 4)) n = 0, ax = ay = 0;
      lx = x;
      ly = y;
      ax += x;
      ay += y;
      if (++n >= 5) {
        const float mx = ax / 5.0f, my = ay / 5.0f;
        const float ex = mx - TX[k % 3], ey = my - TY[k / 3];
        const float e = sqrtf(ex * ex + ey * ey);
        err_sum += e;
        err_max = fmaxf(err_max, e);
        Serial.printf("# test: cross %d at %ld,%ld - tapped %.1f,%.1f, off by %.1f px\n", k + 1, (long)TX[k % 3],
                      (long)TY[k / 3], mx, my, e);
        draw_cross(TX[k % 3], TY[k / 3], TFT_DARKGREY);
        tft.fillCircle(lroundf(mx), lroundf(my), 2, e <= 3 ? TFT_GREEN : e <= 6 ? TFT_YELLOW : TFT_RED);
        wait_release = true;
        n = 0;
        ax = ay = 0;
      }
    } else {
      n = 0;
      ax = ay = 0;
    }
    delay(TOUCH_POLL_MS);
    return;
  }

  // TP_DRAW
  static bool drawn = false, down = false;
  static int32_t px, py;
  static uint32_t good = 0, rate = 0, lat_ms = 0, misses = 0;
  if (!drawn) {
    drawn = true;
    tft.fillScreen(TFT_BLACK);
    tft.fillRect(DISPLAY_W - 22, 0, 22, 12, TFT_DARKGREY);
    tft.setFont(&fonts::Font0);
    tft.setTextDatum(middle_center);
    tft.setTextColor(TFT_WHITE, TFT_DARKGREY);
    tft.drawString("wis", DISPLAY_W - 11, 6);
  }
  const int pen = pen_level();
  touch_episode_check(pen);
  int32_t x, y;
  if (test_read(&x, &y)) {
    good++;
    misses = 0;
    touch_last_ms = now ? now : 1;
    if (!down) {
      if (pen_episode && !episode_pressed) {
        episode_pressed = true;
        lat_ms = ((uint32_t)esp_timer_get_time() - pen_fall_us) / 1000;
      }
      if (x >= DISPLAY_W - 22 && y < 12) {   // "wis"
        drawn = false;
      } else {
        tft.fillCircle(x, y, 1, TFT_YELLOW);
      }
    } else {
      tft.drawLine(px, py, x, y, TFT_YELLOW);
    }
    px = x;
    py = y;
    down = true;
  } else if (down && ++misses >= 3) {
    down = false;
    if (pen == 1) pen_episode = false, episode_pressed = false;
  }
  if ((int32_t)(now - next) >= 0) {   // status line, 4 times a second
    next = now + 250;
    rate = good * 4;
    good = 0;
    char s[40];
    snprintf(s, sizeof(s), "PEN%d z%-4u %3luHz %2lums", pen < 0 ? 9 : pen, XPT.last.read ? XPT.last.z_start : 0,
             (unsigned long)rate, (unsigned long)lat_ms);
    tft.setFont(&fonts::Font0);
    tft.setTextDatum(top_left);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(s, 1, 2);
  }
  delay(TOUCH_POLL_MS);
}
