// core_stub.cpp - pretend core for boards without LoRa/GPS (ESP32 DevKit).
// Same functions as core_lora.cpp, so the whole UI can be tried on a DevKit:
// two fake friends walk around, messages get "delivered" after a second,
// and the Bluetooth setup screen shows a code (nothing really advertises).
#ifndef BOARD_HELTEC_TRACKER
#include <Arduino.h>
#include <Preferences.h>
#include <math.h>
#include "core.h"
#include "hal/power.h"

static uint32_t rev = 1;
static char my_id[5], ble_name[12], my_name[CORE_NAME_LEN + 1];
static bool demo = true;
static uint8_t gid[4] = {0xDE, 0x30, 0x00, 0x01};
static char g_label[21], g_pin[CORE_PIN_LEN + 1];
static char presets[CORE_MAX_PRESETS][CORE_PRESET_LEN + 1];
static int n_presets = 0;
static SendState send_state = SendState::None;
static char send_text[CORE_MAX_TEXT + 1], last_from[CORE_NAME_LEN + 1], last_text[CORE_MAX_TEXT + 1];
static uint32_t sent_at = 0, recv_count = 0, setup_until = 0, setup_code = 0, flash_until = 0;
static bool incoming = false, setup_open = false, setup_done = false;
static String serial_line;
static const char *const DEFAULTS[] = {"Waar ben je?", "Kom naar mij", "Wacht op mij", "Alles goed", "Bij de bar", "Ga naar huis"};
static const char *const FAKE[] = {"Alen", "Karel", "Jan Rechter", "Sanne"};
#define FAKE_N 4

static uint32_t my_color = 0;
static bool lost = false;      // serial "LOST on|off", to see the locked screen

static Preferences prefs;
static void bump() { rev++; }

static void default_presets() {
  memset(presets, 0, sizeof(presets));
  n_presets = sizeof(DEFAULTS) / sizeof(*DEFAULTS);
  for (int i = 0; i < n_presets; i++) strcpy(presets[i], DEFAULTS[i]);
}

void core_begin() {
  uint64_t mac = ESP.getEfuseMac();
  snprintf(my_id, sizeof(my_id), "%02X%02X", (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  snprintf(ble_name, sizeof(ble_name), "Vindje-%s", my_id);
  prefs.begin("lora");
  prefs.getString("name", my_name, sizeof(my_name));
  prefs.getString("glabel", g_label, sizeof(g_label));
  prefs.getString("gpin", g_pin, sizeof(g_pin));
  demo = !g_label[0];
  default_presets();
  if (prefs.getBytesLength("presets") == sizeof(presets)) {
    prefs.getBytes("presets", presets, sizeof(presets));
    n_presets = 0;
    while (n_presets < CORE_MAX_PRESETS && presets[n_presets][0]) n_presets++;
    if (!n_presets) default_presets();
  }
  Serial.printf("ID %s (no radio on this board: simulated)\n", my_id);
}

void core_loop() {
  if (Serial.available()) power_note_activity(PowerWake::SERIAL_IO);
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      serial_line.trim();
      if (serial_line.startsWith("LOST ")) {
        lost = serial_line == "LOST on";
        bump();
      } else if (serial_line.length() && !core_serial_extra(serial_line.c_str()))
        Serial.printf("ERR unknown command\n");
      serial_line = "";
    } else if (serial_line.length() < 96) {
      serial_line += c;
    }
  }
  static uint32_t tick = 0;
  if (send_state == SendState::Sending && millis() - sent_at > 1200) {
    send_state = SendState::Delivered;
    bump();
  }
  if (setup_open && (int32_t)(millis() - setup_until) >= 0) {
    setup_open = false;
    power_hold(POWER_HOLD_SETUP, false);
    bump();
  }
  if (millis() - tick > 2000) {  // fake friends move a bit
    tick = millis();
    bump();
  }
}

uint32_t core_revision() { return rev; }
const char *core_id() { return my_id; }
const char *core_ble_name() { return ble_name; }
const char *core_name() { return my_name; }
void core_set_name(const char *name) {
  size_t n = 0;
  for (const char *c = name; *c && n < CORE_NAME_LEN; c++)
    if (*c >= 0x20 && *c < 0x7f) my_name[n++] = *c;
  my_name[n] = 0;
  prefs.putString("name", my_name);
  bump();
}

uint32_t core_color() { return my_color; }
void core_set_color(uint32_t rgb) {
  my_color = rgb;
  bump();
}
bool core_is_lost() { return lost; }
bool core_take_lost_news(char *, bool *) { return false; }
uint32_t core_friend_color(const char *) { return 0; }
bool core_friend_lost(const char *id) { return strcmp(id, "0A11") == 0; }   // Karel

bool core_demo_group() { return demo; }
void core_group_id_hex(char out[9]) { snprintf(out, 9, "%02X%02X%02X%02X", gid[0], gid[1], gid[2], gid[3]); }
const char *core_group_label() { return g_label; }
const char *core_group_pin() { return g_pin; }
void core_group_join(const char *name, const char *pin) {
  strncpy(g_label, name, sizeof(g_label) - 1);
  strncpy(g_pin, pin, sizeof(g_pin) - 1);
  uint32_t h = 2166136261u;
  for (const char *c = name; *c; c++) h = (h ^ toupper(*c)) * 16777619u;
  for (const char *c = pin; *c; c++) h = (h ^ *c) * 16777619u;
  memcpy(gid, &h, 4);
  demo = false;
  prefs.putString("glabel", g_label);
  prefs.putString("gpin", g_pin);
  bump();
}
void core_group_create(const char *name, char pin_out[CORE_PIN_LEN + 1]) {
  static const char L[] = "ABCDEFGHJKLMNPQRSTUVWXYZ";
  for (int i = 0; i < CORE_PIN_LEN; i++) pin_out[i] = i == 3 ? '-' : L[esp_random() % (sizeof(L) - 1)];
  pin_out[CORE_PIN_LEN] = 0;
  core_group_join(name, pin_out);
}
void core_group_leave() {
  demo = true;
  g_label[0] = g_pin[0] = 0;
  const uint8_t d[4] = {0xDE, 0x30, 0x00, 0x01};
  memcpy(gid, d, 4);
  prefs.remove("glabel");
  prefs.remove("gpin");
  bump();
}

int core_friend_count() { return FAKE_N; }
const char *core_friend_name(int i) { return i >= 0 && i < FAKE_N ? FAKE[i] : ""; }
const char *core_friend_id(int i) {
  static char ids[FAKE_N][5];
  if (i < 0 || i >= FAKE_N) return "";
  snprintf(ids[i], 5, "%04X", 0xA10 + i);
  return ids[i];
}
const char *core_name_of(const char *id) { return id; }

int core_peers(CorePeer *out, int max) {
  int n = 0;
  for (int i = 0; i < 3 && n < max; i++, n++) {   // Sanne has no position yet
    CorePeer &p = out[n];
    memset(&p, 0, sizeof(p));
    snprintf(p.id, sizeof(p.id), "%04X", 0xA10 + i);
    strcpy(p.name, FAKE[i]);
    p.has_distance = true;
    float t = millis() / 20000.0f + i * 2.1f;
    p.distance_m = i == 0 ? 35 + 20 * sinf(t) : i == 1 ? 240 + 60 * sinf(t) : 900 + 300 * sinf(t);
    p.bearing_deg = fmodf(i * 140 + t * 25, 360);
    p.age_s = (millis() / 1000 + i * 7) % 15;
    p.rssi = -70 - 15 * i;
    p.snr = 9 - 4 * i;
  }
  return n;
}

void core_gps(CoreGps *out) {
  out->fix = 2;
  out->sats = 0;
  out->walking = false;
  out->course_deg = 0;
  out->hdop = 0;
}
void core_find_me() { Serial.println("FINDSENT (simulated)"); }
bool core_flashing(char from_name[CORE_NAME_LEN + 1]) {
  if ((int32_t)(millis() - flash_until) >= 0) return false;
  if (from_name) strcpy(from_name, FAKE[0]);
  return true;
}

int core_preset_count() { return n_presets; }
const char *core_preset(int i) { return i >= 0 && i < n_presets ? presets[i] : ""; }
static void save_presets() {
  if (!n_presets) {
    default_presets();
    prefs.remove("presets");
  } else {
    prefs.putBytes("presets", presets, sizeof(presets));
  }
  bump();
}
void core_preset_set(int i, const char *text) {
  if (i < 0 || i > n_presets || i >= CORE_MAX_PRESETS || !text[0]) return;
  memset(presets[i], 0, sizeof(presets[i]));
  strncpy(presets[i], text, CORE_PRESET_LEN);
  if (i == n_presets) n_presets++;
  save_presets();
}
void core_preset_delete(int i) {
  if (i < 0 || i >= n_presets) return;
  for (int k = i; k < n_presets - 1; k++) memcpy(presets[k], presets[k + 1], sizeof(presets[k]));
  memset(presets[--n_presets], 0, sizeof(presets[0]));
  save_presets();
}

bool core_send(const char *text) {
  strncpy(send_text, text, CORE_MAX_TEXT);
  send_state = SendState::Sending;
  sent_at = millis();
  // a fake answer, so the "received" part of the Messages screen can be tried
  strcpy(last_from, FAKE[0]);
  snprintf(last_text, sizeof(last_text), "Oke! (%s)", text);
  recv_count++;
  incoming = true;
  flash_until = millis() + 3000;
  power_note_activity(PowerWake::MESSAGE);
  bump();
  return true;
}
SendState core_send_state() { return send_state; }
const char *core_send_text() { return send_text; }
const char *core_last_from() { return last_from; }
const char *core_last_text() { return last_text; }
uint32_t core_received_count() { return recv_count; }
bool core_take_sent_elsewhere() { return false; }
bool core_take_incoming() {
  bool r = incoming;
  incoming = false;
  return r;
}

bool core_setup_open() { return setup_open; }
uint32_t core_setup_code() { return setup_code; }
uint32_t core_setup_seconds_left() {
  if (!setup_open) return 0;
  int32_t left = (int32_t)(setup_until - millis());
  return left > 0 ? (left + 999) / 1000 : 0;
}
bool core_setup_client() { return false; }
void core_setup_start() {
  if (!setup_open) setup_code = esp_random() % 1000000;
  setup_open = true;
  setup_until = millis() + 120000;
  power_hold(POWER_HOLD_SETUP, true);
  power_note_activity(PowerWake::SETUP);
  bump();
}
void core_setup_stop() {
  setup_open = false;
  power_hold(POWER_HOLD_SETUP, false);
  bump();
}
bool core_take_setup_done() {
  bool r = setup_done;
  setup_done = false;
  return r;
}

__attribute__((weak)) bool core_serial_extra(const char *) { return false; }

void core_radio_stats(uint32_t *tx_count, uint32_t *tx_fail, uint32_t *tx_timeout,
                      uint32_t *last_toa_ms, uint32_t *max_toa_ms, uint8_t *tx_q_hwm) {
  if (tx_count) *tx_count = 0;
  if (tx_fail) *tx_fail = 0;
  if (tx_timeout) *tx_timeout = 0;
  if (last_toa_ms) *last_toa_ms = 0;
  if (max_toa_ms) *max_toa_ms = 0;
  if (tx_q_hwm) *tx_q_hwm = 0;
}

// No radio, GNSS or switched rail here: nothing holds off a light sleep.
void core_power_info(CorePowerInfo *out) {
  memset(out, 0, sizeof(*out));
  out->pos_interval_ms = 0;
}
bool core_light_sleep_begin(uint32_t *max_ms) {
  if (setup_open || Serial.available()) return false;
  if (send_state == SendState::Sending) return false;
  if (max_ms && *max_ms > 2000) *max_ms = 2000;   // the fake friends move every 2 s
  return true;
}
void core_light_sleep_end() {}
void core_vext_changed(bool) {}
void core_prepare_shutdown() {}
#endif
