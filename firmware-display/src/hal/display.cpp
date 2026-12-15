#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>   // esp_reset_reason()
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include "display.h"
#include "boards/board.h"

/* ---- panel settings: change these if the picture looks wrong ---- */
#define BUILTIN_ROTATION 1   // built-in 0.96" screen: 1 or 3 (3 if its text is upside down)
#define BUILTIN_OFFSET_X 26  // built-in screen: coloured noise on a long side -> change by 1-2
#define BUILTIN_OFFSET_Y 1   // coloured noise on a short side -> change by 1
#define TFT_INVERT     false  // true if colours look negative
#define TFT_RGB_ORDER  false  // true if red and blue are swapped
#define TFT_OFFSET_X   2      // picture shifted: the ZJY180 needs 2 px right, 1 px down
#define TFT_OFFSET_Y   1      // (more: raise these; too far: lower them)
/* Touch logging on Serial: "# touch: ..." lines. Off by default for speed; -D TOUCH_LOG=1 to enable. */
#ifndef TOUCH_LOG
#define TOUCH_LOG 0
#endif

/* Touch feel (resistive screen):
 *   TOUCH_RELEASE_MS  a press only ends after this long without contact. A
 *                     resistive film loses contact for a few ms while you
 *                     press; without this a tap is cut in two and gets lost.
 *   TOUCH_SMOOTH      0..7: how much the position is smoothed (higher = calmer
 *                     but slower to follow your finger).
 *   TOUCH_SPI_FREQ    slower SPI = steadier readings from the XPT2046.
 *   TOUCH_SETTLE...   see touch_cb() below: how a press starts and stays put. */
#define TOUCH_RELEASE_MS 60
#define TOUCH_SMOOTH     2
#define TOUCH_SETTLE     2   // readings (15 ms apart) that must agree before a press counts
#define TOUCH_SETTLE_PX  10  // ... within this many pixels (a resistive film wobbles 5-10 px)
#define TOUCH_DEADZONE   7   // wobble smaller than this keeps the pressed point
#define TOUCH_SPI_FREQ   1000000  // slower SPI = steadier XPT2046 resistive readings

#ifndef TFT_SPI_FREQ
#define TFT_SPI_FREQ   27000000  // lower to 20000000 if you see stripes
#endif

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7735S _panel;
  lgfx::Bus_SPI       _bus;
  lgfx::Light_PWM     _light;
  lgfx::Touch_XPT2046 _touch;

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
};

static LGFX tft;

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
      cfg.dma_channel = 0;        // small screen, no DMA needed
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

lgfx::LGFX_Device *display_builtin() { return builtin_ok ? &builtin : nullptr; }

/* Start-up steps on the built-in screen, so a board that hangs or restarts
 * shows where (Serial over USB is lost when the board restarts). */
static int step_y = 14;
void display_builtin_step(const char *text) {
  if (builtin_ok) {   // screen first: it works even when Serial doesn't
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
#endif

static constexpr uint16_t BUF_LINES = 80;   // half-screen DMA double buffers: 2 strips per frame
static DMA_ATTR uint16_t buf1[DISPLAY_W * BUF_LINES];
static DMA_ATTR uint16_t buf2[DISPLAY_W * BUF_LINES];

void display_flush_sync() {}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  const uint32_t w = lv_area_get_width(area);
  const uint32_t h = lv_area_get_height(area);
  tft.startWrite();
  tft.pushImageDMA(area->x1, area->y1, w, h, reinterpret_cast<lgfx::rgb565_t *>(px_map));
  tft.waitDMA();
  tft.endWrite();
  lv_display_flush_ready(disp);
}

/* A resistive press is unreliable at the start (the film is still being
 * pushed in: the first readings are off by 5-10 px) and wobbles while you
 * hold it. So:
 *   1. settle: a press only starts after TOUCH_SETTLE readings in a row that
 *      lie within TOUCH_SETTLE_PX of each other; their average is the point
 *   2. hold still: small wobbles (< TOUCH_DEADZONE px) keep that point, so
 *      a key on the keyboard can't change under your finger
 *   3. drag: once you move further, the position follows (smoothed)
 *   4. release: only after TOUCH_RELEASE_MS without contact */
static bool cal_needed = false;      // no calibration saved yet
static volatile bool cal_requested = false;   // a firm tap came in: calibrate in display_loop()
static lv_obj_t *cal_hint;           // "tap to calibrate" on top of the app

static void touch_cb(lv_indev_t *, lv_indev_data_t *data) {
  if (cal_needed) {
    // Uncalibrated touches would land in the wrong place: ignore them, and
    // start the calibration on the first firm tap (3 readings in a row).
    static int hits = 0;
    uint16_t rx = 0, ry = 0;
    const bool touch = tft.getTouchRaw(&rx, &ry) && rx > 100 && rx < 4000 && ry > 100 && ry < 4000;
    hits = touch ? hits + 1 : 0;
    if (hits >= 3 && !cal_requested) {
      cal_requested = true;
      Serial.println("# touch: tap seen - starting calibration");
    }
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }
  static int32_t last_x = 0, last_y = 0;
  static int32_t sx = 0, sy = 0;          // smoothed position while dragging, x256
  static int32_t ax[TOUCH_SETTLE], ay[TOUCH_SETTLE];
  static int settle_n = 0;
  static bool pressed = false, dragging = false;
  static uint32_t contact_at = 0;
  int32_t x, y;   // signed: a tap just outside the calibrated area can be negative
  if (tft.getTouch(&x, &y)) {
    x = LV_CLAMP(0, x, DISPLAY_W - 1);
    y = LV_CLAMP(0, y, DISPLAY_H - 1);
    contact_at = millis();
    if (!pressed) {
      // 1. settle
      if (settle_n > 0 && (LV_ABS(x - ax[settle_n - 1]) > TOUCH_SETTLE_PX ||
                           LV_ABS(y - ay[settle_n - 1]) > TOUCH_SETTLE_PX))
        settle_n = 0;                     // still moving in: start counting again
      ax[settle_n] = x;
      ay[settle_n] = y;
      if (++settle_n >= TOUCH_SETTLE) {
        int32_t tx = 0, ty = 0;
        for (int i = 0; i < TOUCH_SETTLE; i++) { tx += ax[i]; ty += ay[i]; }
        last_x = (tx + TOUCH_SETTLE / 2) / TOUCH_SETTLE;
        last_y = (ty + TOUCH_SETTLE / 2) / TOUCH_SETTLE;
        pressed = true;
        dragging = false;
        settle_n = 0;
      }
    } else if (!dragging) {
      // 2. hold still unless you really move
      if (LV_ABS(x - last_x) > TOUCH_DEADZONE || LV_ABS(y - last_y) > TOUCH_DEADZONE) {
        dragging = true;
        sx = x * 256;
        sy = y * 256;
        last_x = x;
        last_y = y;
      }
    } else {
      // 3. drag
      sx += (x * 256 - sx) >> TOUCH_SMOOTH;
      sy += (y * 256 - sy) >> TOUCH_SMOOTH;
      last_x = (sx + 128) / 256;
      last_y = (sy + 128) / 256;
    }
  } else if (millis() - contact_at >= TOUCH_RELEASE_MS) {
    pressed = false;                      // 4. really let go
    settle_n = 0;
  }
  data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
#if TOUCH_LOG
  // pressed: screen position + raw XPT2046 values, at most every 100 ms
  static bool was_down = false;
  static uint32_t logged_at = 0;
  const bool down = data->state == LV_INDEV_STATE_PRESSED;
  if (down && (!was_down || millis() - logged_at >= 100)) {
    uint16_t rx = 0, ry = 0;
    tft.getTouchRaw(&rx, &ry);
    Serial.printf("# touch: %s x=%ld y=%ld (screen %ux%u, raw %u %u, PEN=%d)\n", was_down ? "move " : "PRESS",
                  (long)last_x, (long)last_y, DISPLAY_W, DISPLAY_H, rx, ry, digitalRead(PIN_TOUCH_IRQ));
    logged_at = millis();
  } else if (!down && was_down) {
    Serial.printf("# touch: release at x=%ld y=%ld\n", (long)last_x, (long)last_y);
  } else if (!down && settle_n == 0 && digitalRead(PIN_TOUCH_IRQ) == LOW && millis() - logged_at >= 500) {
    // the PEN wire says "pressed" but the touch chip gives no position
    Serial.println("# touch: PEN is LOW but no position read - check MISO (44) and CS2 (4)");
    logged_at = millis();
  }
  was_down = down;
  // every 3 s while nothing is pressed: proof that touch is being read, and what the PEN wire says
  static uint32_t check_at = 0;
  if (!down && millis() - check_at >= 3000) {
    check_at = millis();
    uint16_t rx = 0, ry = 0;
    const int n = tft.getTouchRaw(&rx, &ry);
    Serial.printf("# touch: check - PEN=%d (1 = not pressed, 0 = pressed), raw %s %u %u\n",
                  digitalRead(PIN_TOUCH_IRQ), n ? "touch" : "none", rx, ry);
  }
#endif
  data->point.x = last_x;
  data->point.y = last_y;
}

#if TOUCH_LOG
/* During the calibration LovyanGFX owns the SPI bus, so only the PEN wire is
 * watched here (no SPI): it should go LOW (0) while you press. */
static volatile bool pen_watch = false;
static void pen_task(void *) {
  int last = -1;
  while (pen_watch) {
    const int v = digitalRead(PIN_TOUCH_IRQ);
    if (v != last) Serial.printf("# touch: PEN pin %d = %d %s\n", PIN_TOUCH_IRQ, v, v ? "(not pressed)" : "(PRESSED)");
    last = v;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  vTaskDelete(nullptr);
}
#endif

static void calibrate(bool force) {
  /* force = false: use the saved calibration, or mark it as needed.
   * force = true:  run the calibration now (blocks until all 4 arrows are tapped). */
  uint16_t cal[8];
  Preferences p;
  p.begin("touchcal", false);
  const bool saved = !force && p.getBytesLength("cal") == sizeof(cal);
  if (saved) {
    p.getBytes("cal", cal, sizeof(cal));
  } else {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextDatum(middle_center);
    tft.setFont(&fonts::Font0);
    tft.drawString("Touch calibration", DISPLAY_W / 2, DISPLAY_H / 2 - 12);
    tft.drawString("Tik op het scherm", DISPLAY_W / 2, DISPLAY_H / 2 + 2);
    tft.drawString("om te beginnen", DISPLAY_W / 2, DISPLAY_H / 2 + 14);
    if (!force) {
      // No calibration yet: don't wait here (a board without a touch screen
      // would hang). The board starts normally; the first firm tap on the
      // touch screen starts the calibration (see touch_cb / display_loop).
      cal_needed = true;
      p.end();
      Serial.println("# touch: no calibration yet - tap the touch screen to calibrate");
      return;
    }
    tft.fillScreen(TFT_BLACK);
    tft.drawString("Tap the arrow", DISPLAY_W / 2, DISPLAY_H / 2 - 6);
    tft.drawString("in each corner", DISPLAY_W / 2, DISPLAY_H / 2 + 6);
#if TOUCH_LOG
    Serial.println("# touch: calibration - tap the tip of the arrow in each corner (with a nail or stylus)");
    pen_watch = true;
    xTaskCreate(pen_task, "pen", 2048, nullptr, 1, nullptr);
#endif
    tft.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 12);  // use a stylus or nail
#if TOUCH_LOG
    pen_watch = false;
#endif
    p.putBytes("cal", cal, sizeof(cal));
    Serial.printf("# touch: calibration saved, raw corners %u,%u %u,%u %u,%u %u,%u\n", cal[0], cal[1], cal[2],
                  cal[3], cal[4], cal[5], cal[6], cal[7]);
  }
  p.end();
#if TOUCH_LOG
  if (saved) Serial.printf("# touch: using saved calibration %u,%u %u,%u %u,%u %u,%u\n", cal[0], cal[1], cal[2],
                            cal[3], cal[4], cal[5], cal[6], cal[7]);
#endif
  tft.setTouchCalibrate(cal);
  if (!saved) tft.fillScreen(TFT_BLACK);
}

void display_init() {
  tft.init();
  tft.setRotation(0);  // portrait 128x160
  tft.setBrightness(200);
  tft.fillScreen(TFT_BLACK);

#if defined(BOARD_HELTEC_TRACKER) && BUILTIN_STATUS
  builtin.attach(tft.bus());   // second screen on the same bus
  builtin_ok = builtin.init();
  if (builtin_ok) {
    builtin.setRotation(BUILTIN_ROTATION);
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
  display_builtin_step("0 schermen ok");
  Serial.printf("# display: built-in status screen %s\n", builtin_ok ? "on" : "FAILED");
#endif

  calibrate(false);   // never waits: without a calibration the first tap starts it
  display_builtin_step("0b touch ok, lvgl...");


  lv_display_t *disp = lv_display_create(DISPLAY_W, DISPLAY_H);
  lv_display_set_flush_cb(disp, flush_cb);
  lv_display_set_buffers(disp, buf1, buf2, sizeof(buf1), LV_DISPLAY_RENDER_MODE_PARTIAL);

  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touch_cb);
  lv_timer_set_period(lv_indev_get_read_timer(indev), 15);
  lv_indev_set_scroll_limit(indev, 8);   // a shaky press is still a tap, not a scroll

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

void display_set_brightness(uint8_t level) { tft.setBrightness(level); }

void display_loop() {
  if (!cal_requested) return;
  // wait until the finger is off the screen, then calibrate (blocking; the user is there)
  uint16_t x, y;
  while (tft.getTouchRaw(&x, &y)) delay(20);
  delay(200);
  if (cal_hint) {
    lv_obj_delete(cal_hint);
    cal_hint = nullptr;
  }
  calibrate(true);
  cal_needed = false;
  cal_requested = false;
  lv_obj_invalidate(lv_screen_active());   // draw the app again over the calibration screen
  lv_obj_invalidate(lv_layer_top());
}

void display_forget_calibration() {
  Preferences p;
  p.begin("touchcal", false);
  p.clear();
  p.end();
}

/* ---- screen test (env heltec_tracker_display_test): no LVGL, no LoRa ---- */
void display_test_begin() {
  Serial.printf("# test: CLK %d MOSI %d MISO %d CS1 %d DC %d RES %d BLK %d CS2 %d PEN %d, SPI %d Hz\n",
                PIN_TFT_CLK, PIN_TFT_MOSI, PIN_TFT_MISO, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST, PIN_TFT_BL,
                PIN_TOUCH_CS, PIN_TOUCH_IRQ, TFT_SPI_FREQ);
  const bool ok = tft.init();
  Serial.printf("# test: tft.init() %s\n", ok ? "ok" : "FAILED");
  tft.setRotation(0);
  tft.setBrightness(200);
}

void display_test_loop() {
  static const uint32_t colors[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_BLACK};
  static const char *names[] = {"ROOD", "GROEN", "BLAUW", "ZWART"};
  static int i = 0;
  static uint32_t next = 0;
  if (millis() >= next) {
    next = millis() + 1500;
    tft.fillScreen(colors[i]);
    tft.setTextColor(TFT_WHITE);
    tft.setTextDatum(middle_center);
    tft.setFont(&fonts::Font2);
    tft.drawString(names[i], DISPLAY_W / 2, DISPLAY_H / 2 - 10);
    tft.drawString("tik = stip", DISPLAY_W / 2, DISPLAY_H / 2 + 10);
    Serial.printf("# test: scherm %s\n", names[i]);
    i = (i + 1) % 4;
  }
  uint16_t x, y;
  if (tft.getTouchRaw(&x, &y)) {
    Serial.printf("# test: touch raw %u %u PEN=%d\n", x, y, digitalRead(PIN_TOUCH_IRQ));
    tft.fillCircle(map(x, 300, 3900, 0, DISPLAY_W), map(y, 300, 3900, 0, DISPLAY_H), 3, TFT_YELLOW);
  }
  delay(20);
}
