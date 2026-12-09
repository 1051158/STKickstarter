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

static const char *compassPoint(double deg) {
  static const char *names[] = {"N", "NO", "O", "ZO", "Z", "ZW", "W", "NW"};
  return names[(int)((deg + 22.5) / 45) % 8];
}

void builtin_screen_begin() {
  pinMode(PIN_BUILTIN_TFT_BL, OUTPUT);
  digitalWrite(PIN_BUILTIN_TFT_BL, HIGH);
  tftSpi.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(INITR_MINI160x80_PLUGIN);
  tft.setRotation(1);  // 160 wide, 80 high
  tft.fillScreen(ST77XX_BLACK);
}

void builtin_screen_loop() {
  static uint32_t nextAt = 0;
  if ((int32_t)(millis() - nextAt) < 0) return;
  nextAt = millis() + 1000;

  CoreGps g;
  core_gps(&g);
  CorePeer p;
  bool hasPeer = core_peers(&p, 1) > 0;

  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(0, 0);
  tft.setTextColor(g.fix ? ST77XX_GREEN : ST77XX_YELLOW);
  if (g.fix == 2) tft.print("GPS test");
  else tft.printf("GPS %s %d sat", g.fix ? "fix" : "zoekt", g.sats);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(0, 12);
  if (g.hdop > 0) tft.printf("HDOP %.1f", g.hdop);
  else tft.print("HDOP -");
  tft.setCursor(0, 24);
  tft.printf("ID %s", core_id());

  tft.setCursor(0, 44);
  tft.setTextColor(ST77XX_CYAN);
  if (!hasPeer) {
    tft.print("geen vriend gehoord");
    return;
  }
  tft.print(p.name[0] ? p.name : p.id);
  tft.setCursor(0, 56);
  tft.setTextSize(2);
  if (!p.has_distance) tft.print("eigen GPS?");
  else if (p.distance_m < 1000) tft.printf("%.0fm %s", p.distance_m, compassPoint(p.bearing_deg));
  else tft.printf("%.1fkm %s", p.distance_m / 1000, compassPoint(p.bearing_deg));
}
#endif
