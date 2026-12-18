#ifdef BUILTIN_SCREEN
#include <Adafruit_ST7735.h>
#include "builtin_screen.h"
#include "boards/board.h"
#include "core/core.h"

// Pins of the built-in screen, as in ../firmware
#define TFT_CS 38
#define TFT_DC 40
#define TFT_SCLK 41
#define TFT_MOSI 42

static SPIClass tftSpi(HSPI);
static Adafruit_ST7735 tft(&tftSpi, TFT_CS, TFT_DC, PIN_BUILTIN_TFT_RST);
static GFXcanvas16 canvas(160, 80);   // off-screen framebuffer: 1 burst SPI transfer, zero flicker
static uint32_t lastFrameHash = 0;
static bool frameDrawn = false;

static const char *compassPoint(double deg) {
  static const char *names[] = {"N", "NO", "O", "ZO", "Z", "ZW", "W", "NW"};
  return names[(int)((deg + 22.5) / 45) % 8];
}

static uint32_t hashCanvas() {
  const uint32_t *p = reinterpret_cast<const uint32_t *>(canvas.getBuffer());
  const size_t n = (160 * 80) / 2;
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) {
    h ^= p[i];
    h *= 16777619u;
  }
  return h;
}

void builtin_screen_begin() {
  pinMode(PIN_BUILTIN_TFT_BL, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_BL, HIGH);
  tftSpi.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(INITR_MINI160x80_PLUGIN);
  tft.setSPISpeed(27000000);  // 27 MHz SPI instead of default slow clock
  tft.setRotation(1);         // 160 wide, 80 high
  tft.fillScreen(ST77XX_BLACK);
  frameDrawn = false;
}

void builtin_screen_loop() {
  static uint32_t nextAt = 0;
  if ((int32_t)(millis() - nextAt) < 0) return;
  nextAt = millis() + 1000;

  CoreGps g;
  core_gps(&g);
  CorePeer p;
  bool hasPeer = core_peers(&p, 1) > 0;

  canvas.fillScreen(ST77XX_BLACK);
  canvas.setTextSize(1);
  canvas.setCursor(0, 0);
  canvas.setTextColor(g.fix ? ST77XX_GREEN : ST77XX_YELLOW);
  if (g.fix == 2) canvas.print("GPS test");
  else canvas.printf("GPS %s %d sat", g.fix ? "fix" : "zoekt", g.sats);
  canvas.setTextColor(ST77XX_WHITE);
  canvas.setCursor(0, 12);
  if (g.hdop > 0) canvas.printf("HDOP %.1f", g.hdop);
  else canvas.print("HDOP -");
  canvas.setCursor(0, 24);
  canvas.printf("ID %s", core_id());

  canvas.setCursor(0, 44);
  canvas.setTextColor(ST77XX_CYAN);
  if (core_is_lost()) {
    canvas.setTextSize(2);
    canvas.print("KWIJT");
  } else if (!hasPeer) {
    canvas.print("geen vriend gehoord");
  } else {
    canvas.print(p.name[0] ? p.name : p.id);
    canvas.setCursor(0, 56);
    canvas.setTextSize(2);
    if (!p.has_distance) canvas.print("eigen GPS?");
    else if (p.distance_m < 1000) canvas.printf("%.0fm %s", p.distance_m, compassPoint(p.bearing_deg));
    else canvas.printf("%.1fkm %s", p.distance_m / 1000, compassPoint(p.bearing_deg));
  }

  const uint32_t h = hashCanvas();
  if (frameDrawn && h == lastFrameHash) return;
  lastFrameHash = h;
  frameDrawn = true;
  tft.drawRGBBitmap(0, 0, canvas.getBuffer(), 160, 80);
}
#endif
