#pragma once
/*
 * The board's "brain": LoRa chat, groups, GPS positions, find-me, preset
 * messages and Bluetooth setup for the phone app. The UI only talks to these
 * functions; it never touches the radio or Bluetooth itself.
 *
 *   core_lora.cpp  the real thing (Heltec Wireless Tracker: SX1262 + UC6580).
 *                  This is the existing STKickstarter firmware, with the
 *                  built-in-screen drawing replaced by this interface.
 *   core_stub.cpp  pretend data, so the UI also runs on a board without radio
 *                  or GPS (ESP32 DevKit).
 *
 * Call everything from loop()/LVGL (one thread). core_revision() changes
 * whenever something the UI shows has changed.
 */
#include <stdint.h>

#define CORE_NAME_LEN    12   // board name, printable ASCII (same limit as the app)
#define CORE_MAX_PRESETS  8
#define CORE_PRESET_LEN  26
#define CORE_MAX_TEXT   180
#define CORE_PIN_LEN      7   // "RVV-MVG"
#define CORE_MAX_FRIENDS  9   // a group has at most 10 people

void     core_begin();          // after Serial.begin()
/* Serial commands the core doesn't know are offered here first (hal/heading:
 * "MAG ..."). Return true when handled. A default that handles nothing is in the core. */
bool     core_serial_extra(const char *line);
void     core_loop();           // every loop()
uint32_t core_revision();

/* ---- this board ---- */
const char *core_id();                        // "0E58", from the chip
const char *core_ble_name();                  // "Vindje-0E58"
const char *core_name();                      // "" until set
void        core_set_name(const char *name);  // also what the app writes over Bluetooth

uint32_t    core_color();                     // your colour 0xRRGGBB, 0 until set; friends see it too
void        core_set_color(uint32_t rgb);

/* ---- lost mode ----
 * Your phone marks this board as lost, a friend's board passes it on over the radio. The board then shows nothing
 * but "kwijt" and keeps sending its position. Only your phone unlocks it. */
bool core_is_lost();
bool core_take_lost_news(char name[CORE_NAME_LEN + 1], bool *found);  // true once when a friend's board is lost/found

/* ---- group ---- */
bool        core_demo_group();                // true until a real group is set
void        core_group_id_hex(char out[9]);
const char *core_group_label();               // name typed on this board, "" if set by the app
const char *core_group_pin();                 // PIN typed on this board, "" if set by the app
/* Join or create a group from a name + PIN typed on the board. Every board
 * that types the same name and PIN ends up in the same encrypted group. */
void        core_group_join(const char *name, const char *pin);
void        core_group_create(const char *name, char pin_out[CORE_PIN_LEN + 1]);
void        core_group_leave();               // back to the demo group

/* Friends: names from the app and from the other boards themselves */
int         core_friend_count();
const char *core_friend_name(int i);
const char *core_friend_id(int i);         // board ID ("0E58") of friend i
const char *core_name_of(const char *id);     // friend name, or the ID itself
uint32_t    core_friend_color(const char *id);   // the colour they picked, 0 if not heard yet
bool        core_friend_lost(const char *id);    // marked as lost by its owner

/* ---- other boards: positions ---- */
struct CorePeer {
  char   id[5];
  char   name[CORE_NAME_LEN + 1];
  bool   has_distance;    // false without an own position
  double distance_m;
  double bearing_deg;     // 0 = north
  long   age_s;           // -1: saved before a restart
  float  rssi, snr;
};
int  core_peers(CorePeer *out, int max);      // newest first

struct CoreGps {
  int    fix;             // 0 none, 1 GPS, 2 test position (SETPOS)
  int    sats;
  bool   walking;         // faster than 2 km/h: course is reliable
  double course_deg;
  float  hdop;            // 0: unknown
};
void core_gps(CoreGps *out);
void core_find_me();                           // make the other boards flash
bool core_flashing(char from_name[CORE_NAME_LEN + 1]);  // someone is looking for you

/* ---- preset messages ---- */
int         core_preset_count();
const char *core_preset(int i);
void        core_preset_set(int i, const char *text);   // i == count adds one
void        core_preset_delete(int i);

/* ---- messages ---- */
enum class SendState : uint8_t { None, Sending, Delivered, Failed, QueueFull };
bool        core_send(const char *text);      // queue a message to the group
SendState   core_send_state();                // of the last message sent from the board
const char *core_send_text();
const char *core_last_from();                 // name (or ID) of the last message received
const char *core_last_text();
uint32_t    core_received_count();
bool        core_take_incoming();             // true once per new incoming message
bool        core_take_sent_elsewhere();       // true once after serial TEST sent a message (core_send_text())

/* ---- Bluetooth setup with the phone app ---- */
bool     core_setup_open();
uint32_t core_setup_code();                   // 6 digits shown on screen
uint32_t core_setup_seconds_left();
bool     core_setup_client();                 // a phone is connected right now
void     core_setup_start();                  // same as holding USER for 3 s
void     core_setup_stop();
bool     core_take_setup_done();              // true once after the app wrote its settings

/* ---- radio task telemetry (for LOOP STAT; zeros on core_stub) ---- */
void     core_radio_stats(uint32_t *tx_count, uint32_t *tx_fail, uint32_t *tx_timeout,
                          uint32_t *last_toa_ms, uint32_t *max_toa_ms, uint8_t *tx_q_hwm);

/* ---- power (hal/power.cpp calls these; zeros/no-ops on core_stub) ---- */
struct CorePowerInfo {
  bool     ble_on;            // NimBLE stack initialised (only while setup is open)
  bool     gnss_on;           // GNSS running (VEXT on, out of reset)
  bool     gnss_reset;        // VEXT on but GNSS held in reset (PWR GPS off, screen awake)
  uint8_t  gnss_phase;        // duty cycle: 0 continuous, 1 searching, 2 off
  bool     accel;             // ADXL345 answered
  bool     moving;            // motion (ADXL345 or GPS speed) in the last minute
  bool     still_fix;         // own position kept from a fix while standing still
  uint32_t pos_interval_ms;   // current position broadcast interval
  uint32_t ttff_last_ms;      // last time-to-good-fix after the GNSS came on (0: none yet)
  uint32_t gnss_on_ms;        // total time the GNSS was powered since boot
  uint32_t radio_tx_ms;       // total LoRa time on air since boot
  uint32_t radio_rx_count;    // frames received since boot
};
void core_power_info(CorePowerInfo *out);

/* Light sleep handshake. begin: true when the radio task is idle, no TX is
 * queued or in flight, nothing is due sooner than *max_ms (it is lowered to
 * the next core deadline), the radio lock is taken and LoRa DIO1 is armed as
 * a HIGH-level wake source (its edge interrupt disabled meanwhile). end:
 * restores the DIO1 interrupt, releases the lock and kicks the radio task if
 * a packet arrived. Call end exactly once after every successful begin. */
bool core_light_sleep_begin(uint32_t *max_ms);
void core_light_sleep_end();

/* hal/power switched VEXT (GNSS + built-in TFT rail): restart/stop the GNSS UART. */
void core_vext_changed(bool on);

/* Battery cut-off: radio to sleep, GNSS off, ADXL345 standby. No return to normal. */
void core_prepare_shutdown();
