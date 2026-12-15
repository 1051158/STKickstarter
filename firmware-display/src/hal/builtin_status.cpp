#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include "builtin_status.h"
#include "display.h"
#include "power.h"
#include "core/core.h"
#include "heading.h"

lgfx::LGFX_Device *display_builtin();   // hal/display.cpp: nullptr when there is none

static LGFX_Sprite *frame;   // drawn off-screen, then sent at once: no flicker
static bool alloc_failed = false;
static uint32_t last_sig = 0;
static uint32_t last_draw_ms = 0;
static bool has_drawn = false;

static const char *compass_point(double deg) {
  static const char *names[] = {"N", "NO", "O", "ZO", "Z", "ZW", "W", "NW"};
  return names[(int)((deg + 22.5) / 45) % 8];
}

static uint32_t fnv_mix(uint32_t h, uint32_t v) {
  return (h ^ v) * 16777619u;
}

static uint32_t fnv_str(uint32_t h, const char *s) {
  while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
  return (h ^ 0xffu) * 16777619u;
}

static bool ensure_frame(lgfx::LGFX_Device *d) {
  if (frame) return true;
  if (alloc_failed || !d) return false;
  frame = new LGFX_Sprite(d);
  frame->setColorDepth(16);
  if (!frame->createSprite(d->width(), d->height())) {   // 160 x 80
    delete frame;
    frame = nullptr;
    alloc_failed = true;
  }
  Serial.printf("# status: %dx%d frame %s, free heap %u\n", (int)d->width(), (int)d->height(),
                frame ? "ok" : "FAILED (no memory)", (unsigned)ESP.getFreeHeap());
  return frame != nullptr;
}

void builtin_status_invalidate() { has_drawn = false; }

void builtin_status_begin() {
  has_drawn = false;
  lgfx::LGFX_Device *d = display_builtin();
  if (!d) {
    Serial.printf("# status: built-in screen %s\n", power_builtin_enabled() ? "none" : "off (power mode)");
    return;
  }
  ensure_frame(d);
}

void builtin_status_loop() {
  if (!power_builtin_enabled() || power_is_sleeping()) return;
  lgfx::LGFX_Device *d = display_builtin();
  if (!d || !ensure_frame(d)) return;
  static uint32_t next_at = 0;
  if (has_drawn && (int32_t)(millis() - next_at) < 0) return;
  next_at = millis() + 1000;

  CoreGps g;
  core_gps(&g);
  CorePeer p;
  const bool has_peer = core_peers(&p, 1) > 0;
  char hex[9];
  core_group_id_hex(hex);
  const bool demo = core_demo_group();
  float hd = 0;
  const int hs = heading_state();
  const bool has_hd = (hs == 2 && heading_get(&hd));
  const int8_t bat_pct = power_vbat_pct();
  const bool on_usb = power_on_usb();
  const int bat_bucket = bat_pct >= 0 ? (bat_pct / 5) * 5 : -1;

  // Bucket volatile values (age_s by 10 s / 1 min, heading by 5 deg, battery by 5 %) so the
  // 25.6 KB non-DMA shared-SPI push happens ~10x less often, and never while
  // the user is actively touching the screen (forced at most every 10 s).
  const int hd_bucket = has_hd ? (((int)hd + 2) / 5) * 5 % 360 : -1;
  long age_bucket = -1;
  if (has_peer && p.age_s >= 0) {
    age_bucket = p.age_s < 60 ? (p.age_s / 10) * 10 : 60 + (p.age_s / 60);
  }

  uint32_t sig = 2166136261u;
  sig = fnv_mix(sig, (uint32_t)g.fix);
  sig = fnv_mix(sig, (uint32_t)g.sats);
  sig = fnv_mix(sig, (uint32_t)(g.hdop * 10.0));
  sig = fnv_mix(sig, (uint32_t)demo);
  sig = fnv_str(sig, hex);
  sig = fnv_mix(sig, (uint32_t)hs);
  sig = fnv_mix(sig, (uint32_t)hd_bucket);
  sig = fnv_mix(sig, (uint32_t)bat_bucket);
  sig = fnv_mix(sig, (uint32_t)on_usb);
  sig = fnv_mix(sig, (uint32_t)has_peer);
  if (has_peer) {
    sig = fnv_str(sig, p.name[0] ? p.name : p.id);
    sig = fnv_mix(sig, (uint32_t)age_bucket);
    sig = fnv_mix(sig, (uint32_t)p.has_distance);
    if (p.has_distance) {
      sig = fnv_mix(sig, (uint32_t)(p.distance_m < 1000 ? (int)p.distance_m : (int)(p.distance_m / 100)));
      sig = fnv_mix(sig, (uint32_t)((int)((p.bearing_deg + 22.5) / 45) % 8));
    }
  }
  if (has_drawn && sig == last_sig) return;
  if (has_drawn && display_touch_busy() && (millis() - last_draw_ms) < 10000) return;
  last_sig = sig;
  has_drawn = true;
  last_draw_ms = millis();

  LGFX_Sprite &s = *frame;
  s.fillScreen(TFT_BLACK);
  s.drawRect(0, 0, s.width(), s.height(), 0x39E7);   // grey edge: all of it visible = offsets right
  s.setTextSize(1);
  s.setFont(&fonts::Font0);   // 6 x 8 px

  s.setCursor(3, 3);
  s.setTextColor(g.fix ? TFT_GREEN : TFT_YELLOW);
  if (g.fix == 2) s.print("GPS test (SETPOS)");
  else s.printf("GPS %s %d sat", g.fix ? "fix" : "zoekt", g.sats);

  if (bat_pct >= 0 || on_usb) {
    char bbuf[10];
    if (bat_pct >= 0) snprintf(bbuf, sizeof(bbuf), "%d%%%s", (int)bat_pct, on_usb ? "+" : "");
    else snprintf(bbuf, sizeof(bbuf), "USB");
    const uint16_t bcol = on_usb ? TFT_CYAN : (bat_pct <= 15 ? TFT_RED : bat_pct <= 35 ? TFT_YELLOW : TFT_GREEN);
    s.setTextDatum(top_right);
    s.setTextColor(bcol);
    s.drawString(bbuf, s.width() - 3, 3);
    s.setTextDatum(top_left);
  }

  s.setTextColor(TFT_WHITE);
  s.setCursor(3, 15);
  if (g.hdop > 0) s.printf("HDOP %.1f %s", g.hdop, g.hdop <= 2 ? "goed" : g.hdop <= 5 ? "matig" : "slecht");
  else s.print("HDOP -");
  s.setCursor(3, 27);
  s.printf("ID %s  %s", core_id(), demo ? "demo" : hex);

  s.setCursor(3, 37);
  s.setTextColor(0xAD55);   // light grey
  if (has_hd) s.printf("Kompas %d %s", hd_bucket, compass_point(hd_bucket));
  else if (hs == 1) s.print("Kompas: draai 1x rond");
  else s.print("Kompas: geen");

  s.setCursor(3, 47);
  s.setTextColor(TFT_CYAN);
  if (!has_peer) {
    s.print("geen vriend gehoord");
  } else {
    s.print(p.name[0] ? p.name : p.id);
    if (p.age_s >= 0) {
      if (p.age_s < 10) s.print("  <10s");
      else if (p.age_s < 60) s.printf("  %lds", (p.age_s / 10) * 10);
      else s.printf("  %ldm", p.age_s / 60);
    }
    s.setCursor(3, 61);
    s.setTextSize(2);
    if (!p.has_distance) s.print("eigen GPS?");
    else if (p.distance_m < 1000) s.printf("%.0fm %s", p.distance_m, compass_point(p.bearing_deg));
    else s.printf("%.1fkm %s", p.distance_m / 1000, compass_point(p.bearing_deg));
  }
  display_flush_sync();
  s.pushSprite(0, 0);
  static bool first = true;
  if (first) Serial.println("# status: first frame drawn");
  first = false;
}
