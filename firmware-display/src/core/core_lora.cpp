// core_lora.cpp - the STKickstarter LoRa firmware as the core of the touch-screen build.
// Everything below is the original firmware/src/main.cpp. Changed for the touch screen:
//   - the built-in 80x160 TFT drawing is gone; drawScreen() now tells the UI that something changed
//   - the USER button: hold 3 s = Bluetooth setup (as before); short/long presses are now on the touch screen
//   - setup()/loop() became core_begin()/core_loop(); the core.h functions at the end feed the UI
//   - a group can also be joined/created on the board from a name + PIN (core_group_join/create)
// Radio protocol, encryption, replay protection, GPS, Bluetooth setup and the serial protocol are unchanged.
//
// LoRa chat and friend finder between Heltec Wireless Tracker V1.1/V1.2 boards.
// The Mac app (firmware/chat) talks to the board over USB serial; the board relays over LoRa.
// Each board shares its GNSS position; the screen shows distance and an arrow to the other board.
// Pins from Meshtastic variants/esp32s3/heltec_wireless_tracker/variant.h.
//
// Serial, host to board:  INFO | TEST [text] (message on the demo group) | SEND <n> <text> | READ <from> <n> | GROUP <id hex8> <key hex32> | GROUP demo
// Serial, board to host:  ID <id> | SENT <n> | DELIVERED <n> <rssi> <snr> | FAILED <n>
//                         MSG <from> <n> <rssi> <snr> <text> | READ <from> <n> | ERR <text> | LAST <from> <text>
//                         PRESET <n> <text>: the user sent a preset message with the button
//                         GROUP <id hex8> | FOREIGN <gid hex8> <rssi> <frame hex> | BADTAG <rssi> | REPLAY <from> <ctr>
// Setup, host to board:  SETUP on | SETUP off | SETUP code (prints the code, for automated tests)
// Setup, board to host:  SETUP open | SETUP closed | SETUP code <6 digits> | SETUP unlocked | SETUP wrong code
//                        SETUP locked (write before unlock) | SETUP bad value | NAME <name> | FRIEND <id> <name>
// Test tools:             SNIFF on|off prints RAW <frame hex> for every frame | RAWTX <frame hex> sends bytes as they are
// Location, host to board: FINDME | SETPOS <lat> <lon> | SETPOS off
// Location, board to host: GPS <fix 0|1|2> <sats> <lat> <lon> <kmh> <course> <hdop>
// Tilt (optional ADXL345 on I2C), host to board: TILT
// Tilt, board to host:     TILT none | TILT <x_g> <y_g> <z_g> <pitch> <roll>, also with every GPS report
//                          PEER <id> <lat> <lon> <age_s> <dist_m> <bearing> <rssi> <snr> | FINDME <from> | FINDSENT
//                          age_s is -1 for a position saved before a restart
// Radio packets:          M <from> <n> <text> | A <acker> <origFrom> <n> | R <reader> <origFrom> <n>
//                         P <from> <lat> <lon>[ L] | F <from>
//                         N <from> <color RRGGBB> <flags> <name>: who I am. Flags: L lost, ? please tell me who you are, - none
//                         K <from> <lost board> <tag hex16>: lock yourself, your owner lost you
//                         X <from> <tag hex16>: the lost board's answer to a K that is no longer valid
// Each radio packet travels encrypted for one group: [group ID 4][nonce 12][AES-128-GCM ciphertext][tag 16].
// The plaintext starts with the sender's 4-byte frame counter, so a recorded packet can't be replayed.
#ifdef BOARD_HELTEC_TRACKER   // only on the Tracker; other boards use core_stub.cpp
#include <Arduino.h>
#include <atomic>
#include <Preferences.h>
#include <mbedtls/md.h>
#include <limits.h>
#include "core.h"
#include "members.h"
#include "hal/display.h"
#include "hal/power.h"
#include "boards/board.h"
#include <driver/gpio.h>
#include <mbedtls/gcm.h>
#include <SPI.h>
#include <RadioLib.h>
#include <TinyGPSPlus.h>
#include <NimBLEDevice.h>
#include <Wire.h>

// SX1262
#define LORA_CS 8
#define LORA_SCK 9
#define LORA_MOSI 10
#define LORA_MISO 11
#define LORA_RST 12
#define LORA_BUSY 13
#define LORA_DIO1 14

// The built-in 80x160 TFT (38-42, 21) is no longer driven here: the touch screen
// uses those lines (see boards/board_heltec_tracker.h) and board_init() keeps it in reset.
#define VEXT_EN 3  // active HIGH on V1.1/V1.2, also powers the GNSS

// UC6580 GNSS on UART1, LED and USER button
#define GNSS_RX 33
#define GNSS_TX 34
#define GNSS_RST 35  // active LOW
#define LED_PIN 18
#define BUTTON_PIN 0  // USER button, LOW when pressed

// EU868 g3 sub-band (869.4-869.65 MHz, 10% duty cycle, up to 27 dBm ERP in NL).
#define FREQ_MHZ 869.525
#define BW_KHZ 125.0
#define SF 7
#define CR 5
#define SYNC_WORD RADIOLIB_SX126X_SYNC_WORD_PRIVATE
#define TX_DBM 22

#define MAX_TEXT 180
#define OUTBOX 8
#define TRIES 4
#define ACK_WAIT_MS 1500

#define POS_EVERY_MS 15000   // a position packet is ~110 ms on air, so 0.7% duty cycle
#define REPORT_EVERY_MS 2000

// ADXL345 accelerometer (GY-291 board), optional. The default I2C pins 41/42 drive the screen, so it uses 5 and 6.
// It measures tilt only. Which way the board faces needs a magnetometer as well, see issue #26.
#define ACCEL_SDA 5
#define ACCEL_SCL 6
#define PEER_STALE_S 120
#define NEARBY_M 15          // GNSS error is a few metres: below this an arrow misleads
#define WALKING_KMH 2.0      // above this, GNSS course tells which way the user faces
#define MAX_HDOP 5.0         // fixes with worse satellite geometry (often between buildings) are skipped
#define KEEP_FIX_MS 20000    // how long the last good fix stands in for skipped ones
// UC6580: GPS L1+L5, BeiDou B1I+B2a, GLONASS, Galileo E1+E5a, SBAS and QZSS (same setting as Meshtastic).
// More satellites help in narrow streets, and L5/E5a suffer less from signals bouncing off buildings.
#define GNSS_CONFIG "$CFGSYS,h35155\r\n"
#define FLASH_MS 10000
#define LONG_PRESS_MS 800
#define MAX_PEERS MAX_FRIENDS
#define PRESET_N0 100000     // presets sent from the board count from here; the Mac app uses 1-65535
#define SETUP_PRESS_MS 3000  // holding the button this long opens the setup window
#define SETUP_OPEN_MS 120000
#define SETUP_TRIES 3        // wrong codes before the window closes
#define SECRET_LEN 16
#define NAME_EVERY_MS 300000       // who I am: name and colour, ~120 ms on air
#define NAME_EVERY_LOST_MS 60000   // a lost board without a GPS fix is only heard through this
#define NAME_ASK_MS 120000         // ask unknown boards who they are at most this often

#define GID_LEN 4
#define NONCE_LEN 12
#define TAG_LEN 16
#define OVERHEAD (GID_LEN + NONCE_LEN + TAG_LEN)  // 32 bytes on every radio packet
#define CTR_LEN 4
#define CTR_BLOCK 256         // counters reserved in flash per write
#define MAX_SENDERS 16
#define SAVE_EVERY_MS 60000     // flash wears out after ~100k erases, so changes wait up to a minute
#define SAVE_MAX_DEFER_MS 300000  // defer lazy NVS saves while touch is active, up to 5 min max

// Power (hal/power). Position interval adapts to motion; the GNSS can be duty cycled while the screen sleeps.
// Peers mark a position stale after 120 s (screen_kompas), so a standing board still sends often enough that
// two lost packets in a row don't make it look stale.
#define POS_STILL_BAL_MS 40000     // standing still, balanced mode
#define POS_STILL_ULTRA_MS 55000   // standing still, ultra mode
#define STILL_AFTER_MS 60000       // no motion this long = standing still
#define MOTION_G 0.06f             // ADXL345 change (|dx|+|dy|+|dz| in g) between two samples that counts as motion
#define MOTION_SAMPLE_MS 500       // ADXL345 sample period while awake ...
#define MOTION_SAMPLE_SLEEP_MS 2000  // ... and while the screen sleeps
#define STILL_FIX_MAX_MS 600000    // GNSS duty/off + ADXL345 says we haven't moved: the last good fix stands 10 min
#define GNSS_GOOD_HOLD_MS 3000     // duty cycle: good fixes this long (settled) before the GNSS goes off again
#define GNSS_MAX_SEARCH_MS 90000   // ... or give up after this (cold start, indoors) and try again later
#define GNSS_OFF_MOVING_MS 20000   // GNSS off time while moving
#define GNSS_OFF_STILL_MS 45000    // ... standing still without ADXL345 (we can't tell whether we moved)
#define GNSS_OFF_STILL_ACCEL_MS 300000  // ... standing still, ADXL345 watching: the still fix covers it
#define GNSS_OFF_NOFIX_MS 120000   // ... after a search that found nothing

// Built-in demo group, used until a group is set over Bluetooth or serial. Its key is public, so on it the board
// sends no real GPS positions.
const uint8_t DEMO_GID[GID_LEN] = {0xDE, 0x30, 0x00, 0x01};
const uint8_t DEMO_KEY[16] = {0x4b, 0x69, 0x63, 0x6b, 0x73, 0x74, 0x61, 0x72,
                              0x74, 0x65, 0x72, 0x20, 0x64, 0x65, 0x6d, 0x6f};

// Preset messages, picked with the USER button. The app can replace them over Bluetooth: up to 8, each up to
// 26 characters, which fills two lines at text size 2. These are the defaults until then.
#define MAX_PRESETS 8
#define PRESET_LEN 26
const char *DEFAULT_PRESETS[] = {"Waar ben je?", "Kom naar mij", "Wacht op mij", "Alles goed", "Bij de bar", "Ga naar huis"};
char presets[MAX_PRESETS][PRESET_LEN + 1];
int numPresets = 0;

SPIClass loraSpi(FSPI);
SX1262 radio = new Module(LORA_CS, LORA_DIO1, LORA_RST, LORA_BUSY, loraSpi, SPISettings(8000000, MSBFIRST, SPI_MODE0));
HardwareSerial gnssSerial(1);
TinyGPSPlus gps;
Preferences prefs;
mbedtls_gcm_context gcm;
uint8_t groupId[GID_LEN];
bool demoGroup = true;

struct Peer {
  bool used;
  char id[5];
  double lat, lon;
  uint32_t at;
  float rssi, snr;
  bool restored;  // saved before a restart, so its age is unknown
};
Peer peers[MAX_PEERS];

// The people in the group: from the app over Bluetooth, and from the boards themselves over the radio (N packets).
// Only loop() changes it; the Bluetooth task copies it under bleMux.
Members members;
char myName[NAME_LEN + 1] = "";
uint32_t myColor = 0;          // 0xRRGGBB, 0 = never set
uint32_t nextNameAt = 0, askedAt = 0;
bool askNames = true;          // the next N packet asks the others who they are

// Lost mode. The app gives the board a secret at setup. A lock request carries a tag made from it, so only the
// owner can lock this board, and only the owner's phone can unlock it.
bool lostMode = false;
uint8_t secret[SECRET_LEN];
bool haveSecret = false;
uint32_t lockAt[MAX_FRIENDS];  // when to repeat members.locks[i], 0 = not now
uint8_t voidTag[LOCK_TAG_LEN]; // answer to an old lock request
uint32_t voidAt = 0;
char lostNewsId[5] = "";       // the UI shows this once
bool lostNewsFound = false;

// The friend's name for a board ID, or the ID itself
const char *nameOf(const char *id) {
  Friend *f = members.find(id);
  return f ? f->name : id;
}

void soon(uint32_t &at, uint32_t ms) {
  const uint32_t t = (millis() + ms) | 1;
  if (!at || (int32_t)(at - t) > 0) at = t;
}

// Setup window. The Bluetooth callbacks run in the NimBLE task: they check a write and set an event, loop() acts on it.
bool setupOpen = false;
uint32_t setupUntil = 0, setupCode = 0;
char bleName[12];

// Highest frame counter heard per sender, to drop replays
struct Sender {
  char id[5];
  uint32_t ctr;
  uint32_t at;
};
Sender senders[MAX_SENDERS];
uint32_t txCtr = 0, txCtrEnd = 0;  // own counter and the end of the block reserved in flash
bool peersDirty = false, sendersDirty = false, sniff = false;
uint32_t savedAt = 0;

bool simPos = false;  // test position from SETPOS, for indoor testing
double simLat = 0, simLon = 0;
double fixLat = 0, fixLon = 0;  // last GNSS fix with HDOP <= MAX_HDOP
uint32_t fixAt = 0;             // when it came in, 0 = none yet
unsigned presetCount = 0;      // messages sent from the board, for numbering
unsigned presetN = 0;          // number of the last message sent from the board
SendState sendState = SendState::None;
char sendText[MAX_TEXT + 1] = "";
bool incoming = false;         // a new message arrived (the UI shows it once)
bool sentElsewhere = false;    // TEST on serial sent a message: the UI adds it to the chat
bool setupDone = false;        // the app wrote its settings and closed setup
bool radioOk = true;
volatile uint32_t revision = 0;
char groupLabel[21] = "", groupPin[8] = "";  // set when the group was typed on the board
uint32_t flashUntil = 0, nextPosAt = 0, nextReportAt = 0, buttonDownAt = 0;
char flashFrom[5] = "";

struct Pending {
  bool active;
  unsigned n;
  uint8_t tries;
  uint32_t nextAt;
  String text;
};
Pending outbox[OUTBOX];

struct Seen {
  char from[5];
  unsigned n;
  uint32_t at;
};
Seen seen[16];
uint8_t seenNext = 0;

char myId[5];
uint32_t sentCount = 0, recvCount = 0;
portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;  // guards what loop() and the Bluetooth task share
float lastRssi = 0, lastSnr = 0;
float pktRssi = 0, pktSnr = 0;  // cached per-packet metrics from radioTask (loop() never touches radio SPI)
String lastText = "";
char lastFrom[5] = "-";
String serialLine;

// Dedicated FreeRTOS radio task (core 0, prio 5) owns all radio.* calls after core_begin().
// Keeps 100-360 ms LoRa transmissions completely off loop()/LVGL while turning around to RX
// within microseconds of TX_DONE so peer ACKs (+30 ms) are never missed.
static constexpr uint32_t RADIO_NOTIFY_DIO1 = 1u << 0;
static constexpr uint32_t RADIO_NOTIFY_TXQ  = 1u << 1;

struct RadioTxItem {
  uint16_t len;
  uint8_t frame[256];
};
struct RadioRxItem {
  int16_t state;
  uint16_t len;
  float rssi;
  float snr;
  uint8_t frame[256];
};

static TaskHandle_t radioTaskHandle = nullptr;
static QueueHandle_t radioTxQ = nullptr;
static QueueHandle_t radioRxQ = nullptr;
// Held by the radio task while it talks to the SX1262, and by core_light_sleep_begin() for the whole light
// sleep: the other core is stalled at an arbitrary point by esp_light_sleep_start(), never mid-SPI this way.
static SemaphoreHandle_t radioLock = nullptr;
static volatile bool radioTxBusy = false;   // a transmission is on air (radio task's txActive)
static std::atomic<uint32_t> radioToaTotalMs{0};
static std::atomic<uint32_t> radioRxCount{0};
static std::atomic<uint32_t> radioTxCount{0};
static std::atomic<uint32_t> radioTxFail{0};
static std::atomic<uint32_t> radioTxTimeout{0};
static std::atomic<uint32_t> radioLastToaMs{0};
static std::atomic<uint32_t> radioMaxToaMs{0};
static std::atomic<uint8_t> radioTxQHwm{0};

void IRAM_ATTR onDio1() {
  if (radioTaskHandle) {
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(radioTaskHandle, RADIO_NOTIFY_DIO1, eSetBits, &woken);
    if (woken) portYIELD_FROM_ISR();
  }
}

static void radioTask(void *) {
  bool txActive = false;
  uint32_t txStartMs = 0;
  uint32_t txDeadline = 0;
  RadioTxItem tx;
  RadioRxItem rx;

  for (;;) {
    TickType_t waitTicks;
    if (txActive) {
      int32_t rem = (int32_t)(txDeadline - millis());
      waitTicks = rem > 0 ? pdMS_TO_TICKS((uint32_t)rem) : 0;
    } else {
      waitTicks = pdMS_TO_TICKS(500);   // DIO1 and sendFrame() notify; this is only a safety net
    }

    uint32_t bits = 0;
    xTaskNotifyWait(0, RADIO_NOTIFY_DIO1 | RADIO_NOTIFY_TXQ, &bits, waitTicks);
    xSemaphoreTake(radioLock, portMAX_DELAY);

    if (txActive) {
      bool done = false;
      if (bits & RADIO_NOTIFY_DIO1) {
        if (radio.getIrqFlags() & RADIOLIB_SX126X_IRQ_TX_DONE) {
          radio.finishTransmit();
          uint32_t toa = millis() - txStartMs;
          radioLastToaMs.store(toa, std::memory_order_relaxed);
          if (toa > radioMaxToaMs.load(std::memory_order_relaxed)) radioMaxToaMs.store(toa, std::memory_order_relaxed);
          radioToaTotalMs.fetch_add(toa, std::memory_order_relaxed);
          radioTxCount.fetch_add(1, std::memory_order_relaxed);
          done = true;
        }
      }
      if (!done && (int32_t)(millis() - txDeadline) >= 0) {
        radio.finishTransmit();
        radioTxTimeout.fetch_add(1, std::memory_order_relaxed);
        Serial.printf("ERR radio tx timeout\n");
        done = true;
      }
      if (done) {
        radio.startReceive();
        txActive = false;
      }
    } else if (bits & RADIO_NOTIFY_DIO1) {
      uint32_t irq = radio.getIrqFlags();
      if (irq & (RADIOLIB_SX126X_IRQ_RX_DONE | RADIOLIB_SX126X_IRQ_CRC_ERR)) {
        size_t len = radio.getPacketLength();
        if (len > sizeof(rx.frame)) len = sizeof(rx.frame);
        rx.len = (uint16_t)len;
        rx.state = radio.readData(rx.frame, len);
        rx.rssi = radio.getRSSI();
        rx.snr = radio.getSNR();
        radio.startReceive();
        radioRxCount.fetch_add(1, std::memory_order_relaxed);
        if (radioRxQ) xQueueSend(radioRxQ, &rx, 0);
        power_wake();   // loop() may be idling in SLEEP: handle the frame now
      }
    }

    if (!txActive && radioTxQ && xQueueReceive(radioTxQ, &tx, 0) == pdTRUE) {
      txStartMs = millis();
      uint32_t toaMs = (uint32_t)(radio.getTimeOnAir(tx.len) / 1000ULL);
      int16_t st = radio.startTransmit(tx.frame, tx.len);
      if (st != RADIOLIB_ERR_NONE) {
        radioTxFail.fetch_add(1, std::memory_order_relaxed);
        Serial.printf("ERR radio tx %d\n", st);
        radio.startReceive();
      } else {
        txActive = true;
        txDeadline = txStartMs + (toaMs * 5u) / 4u + 100u;
      }
    }
    radioTxBusy = txActive;
    xSemaphoreGive(radioLock);
  }
}

uint8_t accelAddr = 0;  // 0 when no ADXL345 answered
uint32_t motionAt = 0;  // last motion seen by the ADXL345 or GPS speed (0: never)
bool stillFixOk(uint32_t now);

// Own position: 2 = test position, 1 = GNSS fix, 0 = unknown
int ownPos(double &lat, double &lon) {
  if (simPos) {
    lat = simLat;
    lon = simLon;
    return 2;
  }
  if (gps.location.isValid() && gps.location.age() < 5000 && gps.hdop.isValid() && gps.hdop.hdop() <= MAX_HDOP) {
    fixLat = gps.location.lat();
    fixLon = gps.location.lng();
    fixAt = millis() | 1;
  }
  // KEEP_FIX_MS as before; only with the GNSS duty cycled/off and the ADXL345 confirming we stood still since
  // the fix does that fix stand longer (stillFixOk).
  if (fixAt && ((int32_t)(millis() - fixAt) < KEEP_FIX_MS || stillFixOk(millis()))) {  // signed: fixAt can be 1 ms ahead (| 1)
    lat = fixLat;
    lon = fixLon;
    return 1;
  }
  return 0;
}

const char *compassPoint(double deg) {
  static const char *names[] = {"N", "NO", "O", "ZO", "Z", "ZW", "W", "NW"};
  return names[(int)((deg + 22.5) / 45) % 8];
}

Peer *latestPeer() {
  Peer *best = nullptr;
  for (auto &p : peers)
    if (p.used && (!best || (int32_t)(p.at - best->at) > 0)) best = &p;
  return best;
}

// The touch UI redraws from core.h; this only tells it that something changed.
void drawScreen() { revision++; }

// Queue a message from the board itself; the Mac app hears about it through PRESET.
bool sendOwn(const char *text) {
  strncpy(sendText, text, MAX_TEXT);
  sendText[MAX_TEXT] = 0;
  for (auto &p : outbox) {
    if (!p.active) {
      presetN = PRESET_N0 + presetCount++ % 100000;
      p = {true, presetN, 0, millis(), String(sendText)};
      sendState = SendState::Sending;
      Serial.printf("PRESET %u %s\n", presetN, sendText);
      drawScreen();
      return true;
    }
  }
  sendState = SendState::QueueFull;
  drawScreen();
  return false;
}

void sendFrame(const uint8_t *frame, size_t len) {
  if (!radioOk || !radioTxQ || !radioTaskHandle) {
    Serial.printf("ERR radio not ready\n");
    return;
  }
  if (len > sizeof(RadioTxItem::frame)) {
    Serial.printf("ERR packet too long\n");
    return;
  }
  RadioTxItem item;
  item.len = (uint16_t)len;
  memcpy(item.frame, frame, len);
  if (xQueueSend(radioTxQ, &item, 0) != pdTRUE) {
    radioTxFail.fetch_add(1, std::memory_order_relaxed);
    Serial.printf("ERR radio tx queue full\n");
    return;
  }
  uint8_t depth = (uint8_t)uxQueueMessagesWaiting(radioTxQ);
  if (depth > radioTxQHwm.load(std::memory_order_relaxed)) radioTxQHwm.store(depth, std::memory_order_relaxed);
  xTaskNotify(radioTaskHandle, RADIO_NOTIFY_TXQ, eSetBits);
}

// Non-blocking ACK queue: waits 30 ms so the sender switches to RX without stalling the MCU/LVGL.
struct PendingAck {
  bool active;
  uint32_t sendAt;
  char packet[32];
  size_t len;
};
PendingAck pendingAcks[4];

void queueAck(const char *from, unsigned n) {
  for (auto &a : pendingAcks) {
    if (!a.active) {
      int k = snprintf(a.packet, sizeof(a.packet), "A %s %s %u", myId, from, n);
      if (k > 0 && (size_t)k < sizeof(a.packet)) {
        a.len = (size_t)k;
        a.sendAt = millis() + 30;
        a.active = true;
      }
      return;
    }
  }
}

// Encrypts [counter][text packet] for our group; the group ID goes along unencrypted but authenticated.
void transmit(const char *packet, size_t packetLen) {
  size_t len = CTR_LEN + packetLen;
  uint8_t frame[256], plain[256];
  if (len > sizeof(frame) - OVERHEAD) {
    Serial.printf("ERR packet too long\n");
    return;
  }
  // Reserve the next block of counters before using it, so a restart never reuses one.
  if (txCtr == txCtrEnd) prefs.putUInt("ctr", txCtrEnd += CTR_BLOCK);
  memcpy(plain, &txCtr, CTR_LEN);  // little-endian on the ESP32
  txCtr++;
  memcpy(plain + CTR_LEN, packet, packetLen);
  memcpy(frame, groupId, GID_LEN);
  esp_fill_random(frame + GID_LEN, NONCE_LEN);
  mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, frame + GID_LEN, NONCE_LEN, groupId, GID_LEN, plain,
                            frame + GID_LEN + NONCE_LEN, TAG_LEN, frame + GID_LEN + NONCE_LEN + len);
  sendFrame(frame, len + OVERHEAD);
}

void serviceAcks() {
  const uint32_t now = millis();
  for (auto &a : pendingAcks) {
    if (a.active && (int32_t)(now - a.sendAt) >= 0) {
      a.active = false;
      transmit(a.packet, a.len);
    }
  }
}

// The replay table is saved per group: rejoining a group brings its counters back, so its old packets stay out.
const char *sendersKey() {
  static char key[10];
  snprintf(key, sizeof(key), "s%02x%02x%02x%02x", groupId[0], groupId[1], groupId[2], groupId[3]);
  return key;
}

void loadSenders() {
  memset(senders, 0, sizeof(senders));
  if (prefs.getBytesLength(sendersKey()) == sizeof(senders)) prefs.getBytes(sendersKey(), senders, sizeof(senders));
  for (auto &s : senders) s.at = 0;  // millis from before the restart mean nothing now
}

// Saved data: the replay table, the peers and the last message. Restored at boot.
void saveState() {
  if (peersDirty) prefs.putBytes("peers", peers, sizeof(peers));
  if (sendersDirty) prefs.putBytes(sendersKey(), senders, sizeof(senders));
  peersDirty = sendersDirty = false;
  savedAt = millis();
}

void restoreState() {
  if (prefs.getBytesLength("peers") == sizeof(peers)) prefs.getBytes("peers", peers, sizeof(peers));
  for (auto &p : peers) {
    p.restored = p.used;
    p.at = 0;  // millis from before the restart mean nothing now
  }
  loadSenders();
  String last = prefs.getString("last");
  int space = last.indexOf(' ');
  if (space == 4) {
    strcpy(lastFrom, last.substring(0, 4).c_str());
    lastText = last.substring(5);
  }
}

// On a group change: the peers and last message go, the replay table becomes the new group's.
void forgetState() {
  memset(peers, 0, sizeof(peers));
  strcpy(lastFrom, "-");
  lastText = "";
  peersDirty = false;
  prefs.remove("peers");
  prefs.remove("last");
  loadSenders();
}

// True if the counter is newer than the last one from this sender. A new sender is saved right away.
bool freshCounter(const char *from, uint32_t ctr) {
  Sender *slot = nullptr;
  for (auto &s : senders)
    if (strcmp(s.id, from) == 0) slot = &s;
  if (slot && ctr <= slot->ctr) return false;
  bool isNew = !slot;
  if (isNew) {
    slot = &senders[0];  // an empty slot, else the sender heard longest ago
    for (auto &s : senders)
      if (!s.id[0] || (slot->id[0] && (int32_t)(s.at - slot->at) < 0)) slot = &s;
    strcpy(slot->id, from);
  }
  slot->ctr = ctr;
  slot->at = millis();
  sendersDirty = true;
  if (isNew) saveState();
  return true;
}

// Retries arrive within ~8 s. The window stops a restarted Mac app that reuses numbers from being muted.
bool alreadySeen(const char *from, unsigned n) {
  for (auto &s : seen)
    if (s.n == n && strcmp(s.from, from) == 0 && millis() - s.at < 30000) return true;
  strcpy(seen[seenNext].from, from);
  seen[seenNext].n = n;
  seen[seenNext].at = millis();
  seenNext = (seenNext + 1) % 16;
  return false;
}

void toHex(const uint8_t *b, size_t n, char *out);
bool fromHex(const char *s, uint8_t *out, size_t n);

void saveMembers() {
  prefs.putBytes("friends", members.friends, sizeof(members.friends));
  prefs.putBytes("locks", members.locks, sizeof(members.locks));
}

// What the owner's phone puts in a lock request: SHA-256("VINDJE LOST" + secret + board ID), first 8 bytes.
void lockTag(uint8_t out[LOCK_TAG_LEN]) {
  uint8_t text[11 + SECRET_LEN + 4], hash[32];
  memcpy(text, "VINDJE LOST", 11);
  memcpy(text + 11, secret, SECRET_LEN);
  memcpy(text + 11 + SECRET_LEN, myId, 4);
  mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), text, sizeof(text), hash);
  memcpy(out, hash, LOCK_TAG_LEN);
}

void setLost(bool lost) {
  if (lost == lostMode) return;
  lostMode = lost;
  prefs.putBool("lost", lost);
  for (auto &p : outbox) p.active = false;
  Serial.printf("LOST %s\n", lost ? "on" : "off");
  nextNameAt = 0;
  soon(nextNameAt, 500);   // tell the group
  nextPosAt = millis() + 1500;
  power_note_activity(PowerWake::SETUP);
  drawScreen();
}

// A board told whether it is lost, in a position or name packet.
void heardMember(const char *id, bool lost) {
  const Heard h = members.heard(id, lost);
  if (h == Heard::SendLock) {
    const int i = members.lockFor(id) - members.locks;
    soon(lockAt[i], random(200, 1500));   // a random wait, because other boards repeat the same request
  } else if (h != Heard::Nothing) {
    strcpy(lostNewsId, id);
    lostNewsFound = h == Heard::NowFound;
    Serial.printf("%s %s\n", lostNewsFound ? "FOUND" : "LOST", id);
    saveMembers();
    drawScreen();
  }
}

// N, K and X packets: who is who, and who is lost.
void handleMember(const char *pkt) {
  char a[5] = "", b[5] = "", flag = 0, hex[17] = "";
  uint8_t tag[LOCK_TAG_LEN];
  unsigned long color = 0;
  int textAt = 0;
  if (demoGroup) return;
  if (sscanf(pkt, "N %4s %6lx %c %n", a, &color, &flag, &textAt) == 3) {
    if (strcmp(a, myId) == 0) return;
    taskENTER_CRITICAL(&bleMux);
    const bool changed = members.learn(a, textAt ? pkt + textAt : "", color, millis());
    taskEXIT_CRITICAL(&bleMux);
    if (changed) {
      Serial.printf("FRIEND %s %s\n", a, nameOf(a));
      saveMembers();
      drawScreen();
    }
    if (flag == '?') soon(nextNameAt, random(500, 5000));
    heardMember(a, flag == 'L');
  } else if (sscanf(pkt, "K %4s %4s %16s", a, b, hex) == 3 && fromHex(hex, tag, sizeof(tag))) {
    if (strcmp(b, myId) == 0) {
      uint8_t mine[LOCK_TAG_LEN];
      lockTag(mine);
      if (haveSecret && memcmp(tag, mine, sizeof(tag)) == 0) {
        if (lostMode) soon(nextNameAt, random(200, 1000));   // they missed that we are locked
        setLost(true);
      } else {
        memcpy(voidTag, tag, sizeof(tag));
        soon(voidAt, random(200, 1000));
      }
      return;
    }
    for (int i = 0; i < MAX_FRIENDS; i++)   // someone else just sent it: no need to repeat it now
      if (members.locks[i].id[0] && strcmp(members.locks[i].id, b) == 0) lockAt[i] = 0;
    if (members.addLock(b, tag)) saveMembers();
  } else if (sscanf(pkt, "X %4s %16s", a, hex) == 2 && fromHex(hex, tag, sizeof(tag))) {
    if (members.dropLock(a, tag)) saveMembers();
  }
}

void serviceMembers() {
  const uint32_t now = millis();
  char pkt[48];
  if (demoGroup) return;   // anyone can read along there, so no names
  if ((int32_t)(now - nextNameAt) >= 0) {
    const int k = snprintf(pkt, sizeof(pkt), "N %s %06lX %c %s", myId, (unsigned long)myColor,
                           lostMode ? 'L' : askNames ? '?' : '-', myName);
    transmit(pkt, (size_t)k);
    askNames = false;
    nextNameAt = (now + (lostMode ? NAME_EVERY_LOST_MS : NAME_EVERY_MS) + random(0, 10000)) | 1;
  }
  for (int i = 0; i < MAX_FRIENDS; i++) {
    if (!lockAt[i] || (int32_t)(now - lockAt[i]) < 0) continue;
    lockAt[i] = 0;
    if (!members.locks[i].id[0] || members.locks[i].confirmed) continue;
    char hex[2 * LOCK_TAG_LEN + 1];
    toHex(members.locks[i].tag, LOCK_TAG_LEN, hex);
    const int k = snprintf(pkt, sizeof(pkt), "K %s %s %s", myId, members.locks[i].id, hex);
    transmit(pkt, (size_t)k);
    Serial.printf("LOCKSENT %s\n", members.locks[i].id);
  }
  if (voidAt && (int32_t)(now - voidAt) >= 0) {
    voidAt = 0;
    char hex[2 * LOCK_TAG_LEN + 1];
    toHex(voidTag, LOCK_TAG_LEN, hex);
    transmit(pkt, (size_t)snprintf(pkt, sizeof(pkt), "X %s %s", myId, hex));
  }
}

void handleRadio(const char *pkt, size_t pktLen) {
  if (!pktLen) return;
  float rssi = pktRssi, snr = pktSnr;
  char kind = pkt[0];
  char a[5] = "", b[5] = "";
  unsigned n = 0;
  int textAt = 0;

  if (!demoGroup && sscanf(pkt, "%*c %4s", a) == 1 && strcmp(a, myId) != 0) {
    const Friend *f = members.find(a);
    if ((!f || !f->color) && (!askedAt || millis() - askedAt > NAME_ASK_MS)) {   // who is this?
      askedAt = millis() | 1;
      askNames = true;
      soon(nextNameAt, random(1000, 4000));
    }
  }
  if (strchr("NKX", kind)) return handleMember(pkt);
  if (lostMode && strchr("MAR", kind)) return;   // nobody reads it here, so don't answer or keep it

  if (kind == 'M' && sscanf(pkt, "M %4s %u %n", a, &n, &textAt) == 2 && textAt > 0) {
    if (strcmp(a, myId) == 0) return;
    queueAck(a, n);  // non-blocking 30 ms turnaround so LVGL/touch/GNSS keep running
    if (alreadySeen(a, n)) return;  // a retry whose ack got lost
    lastRssi = rssi;
    lastSnr = snr;
    strcpy(lastFrom, a);
    lastText = pkt + textAt;
    for (unsigned i = 0; i < lastText.length(); i++)
      if ((uint8_t)lastText[i] < 0x20 || lastText[i] == 0x7F) lastText.setCharAt(i, ' ');  // keep one line per message on serial
    recvCount++;
    char lastBuf[6 + MAX_TEXT];
    snprintf(lastBuf, sizeof(lastBuf), "%s %s", a, lastText.c_str());
    prefs.putString("last", lastBuf);
    Serial.printf("MSG %s %u %.0f %.1f %s\n", a, n, rssi, snr, lastText.c_str());
    incoming = true;
    power_note_activity(PowerWake::MESSAGE);   // light the screen for it
    drawScreen();
  } else if (kind == 'A' && sscanf(pkt, "A %4s %4s %u", a, b, &n) == 3 && strcmp(b, myId) == 0) {
    for (auto &p : outbox) {
      if (p.active && p.n == n) {
        p.active = false;
        lastRssi = rssi;
        lastSnr = snr;
        Serial.printf("DELIVERED %u %.0f %.1f\n", n, rssi, snr);
        if (n == presetN) sendState = SendState::Delivered;
        drawScreen();
      }
    }
  } else if (kind == 'R' && sscanf(pkt, "R %4s %4s %u", a, b, &n) == 3 && strcmp(b, myId) == 0) {
    Serial.printf("READ %s %u\n", a, n);
  } else if (kind == 'P' && sscanf(pkt, "P %4s %n", a, &textAt) == 1 && textAt > 0 && strcmp(a, myId) != 0) {
    char *end;
    double plat = strtod(pkt + textAt, &end), plon = strtod(end, &end);
    if (plat < -90 || plat > 90 || plon < -180 || plon > 180) return;
    Peer *slot = nullptr;
    for (auto &p : peers)
      if (p.used && strcmp(p.id, a) == 0) slot = &p;
    bool isNew = !slot;
    for (auto &p : peers)
      if (!slot && !p.used) slot = &p;
    if (!slot) slot = &peers[0];
    *slot = {true, "", plat, plon, millis(), rssi, snr, false};
    strcpy(slot->id, a);
    peersDirty = true;
    if (isNew) saveState();
    heardMember(a, *end && strstr(end, " L"));
    nextReportAt = 0;  // report the new position right away
    drawScreen();
  } else if (kind == 'F' && sscanf(pkt, "F %4s", a) == 1 && strcmp(a, myId) != 0) {
    strcpy(flashFrom, a);
    flashUntil = millis() + FLASH_MS;
    Serial.printf("FINDME %s\n", a);
    power_note_activity(PowerWake::FINDME);
    drawScreen();
  }
}

void toHex(const uint8_t *b, size_t n, char *out) {
  static const char HEX_LUT[16] = {'0','1','2','3','4','5','6','7','8','9','A','B','C','D','E','F'};
  for (size_t i = 0; i < n; i++) {
    out[2 * i]     = HEX_LUT[b[i] >> 4];
    out[2 * i + 1] = HEX_LUT[b[i] & 0x0F];
  }
  out[2 * n] = 0;
}

static inline int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool fromHex(const char *s, uint8_t *out, size_t n) {
  for (size_t i = 0; i < n; i++) {
    int hi = hexNibble(s[2 * i]);
    if (hi < 0) return false;
    int lo = hexNibble(s[2 * i + 1]);
    if (lo < 0) return false;
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return s[2 * n] == '\0';
}

void printLast() {
  if (lastText.length()) Serial.printf("LAST %s %s\n", lastFrom, lastText.c_str());
}

// Drops frames for other groups, frames that fail the tag check and replays, then hands the text packet on.
void receiveFrame(const uint8_t *frame, size_t len) {
  if (sniff) {
    char raw[2 * 256 + 1];
    toHex(frame, len, raw);
    Serial.printf("RAW %s\n", raw);
  }
  if (len < OVERHEAD + CTR_LEN) return;
  float rssi = pktRssi;
  char hex[2 * 24 + 1];
  if (memcmp(frame, groupId, GID_LEN) != 0) {
    char gid[2 * GID_LEN + 1];
    toHex(frame, GID_LEN, gid);
    toHex(frame, min(len, (size_t)24), hex);
    Serial.printf("FOREIGN %s %.0f %s\n", gid, rssi, hex);
    return;
  }
  size_t textLen = len - OVERHEAD;
  char text[256];
  if (mbedtls_gcm_auth_decrypt(&gcm, textLen, frame + GID_LEN, NONCE_LEN, frame, GID_LEN, frame + len - TAG_LEN,
                               TAG_LEN, frame + GID_LEN + NONCE_LEN, (uint8_t *)text) != 0) {
    Serial.printf("BADTAG %.0f\n", rssi);
    return;
  }
  text[textLen] = 0;
  uint32_t ctr;
  memcpy(&ctr, text, CTR_LEN);
  char from[5] = "";
  if (sscanf(text + CTR_LEN, "%*c %4s", from) != 1) return;
  if (!freshCounter(from, ctr)) {
    Serial.printf("REPLAY %s %lu\n", from, (unsigned long)ctr);
    return;
  }
  // Messages, read receipts and find-mes come from user actions, so they're rare: save the counter right away,
  // or a replay right after a power cut would get through. Positions and acks wait for the lazy save. That's
  // safe: after a restart the outbox is empty, so a replayed ack does nothing, and a replayed position is
  // less than a minute old.
  if (strchr("MRF", text[CTR_LEN])) saveState();
  handleRadio(text + CTR_LEN, textLen - CTR_LEN);
}

void printGroup() {
  char gid[2 * GID_LEN + 1];
  toHex(groupId, GID_LEN, gid);
  Serial.printf("GROUP %s\n", gid);
}

void failMessage(Pending &p) {
  p.active = false;
  Serial.printf("FAILED %u\n", p.n);
  if (p.n == presetN) sendState = SendState::Failed;
}

// Switches group. Seen messages and the outbox belong to the old group, so they go.
void useGroup(const uint8_t *gid, const uint8_t *key, bool demo) {
  memcpy(groupId, gid, GID_LEN);
  mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 128);
  demoGroup = demo;
  for (auto &p : outbox)
    if (p.active) failMessage(p);
  memset(seen, 0, sizeof(seen));
}

// Joins a group from 4 ID bytes and 16 key bytes, as sent by GROUP over serial or the group characteristic.
// Null or the demo group's own bytes go back to the demo group. Stored, so the group survives a restart.
void setGroup(const uint8_t *group, bool clearLabel = true) {
  uint8_t now[GID_LEN + 16];
  if (clearLabel && group && !demoGroup && prefs.getBytesLength("group") == sizeof(now) &&
      prefs.getBytes("group", now, sizeof(now)) == sizeof(now) && memcmp(group, now, sizeof(now)) == 0) {
    printGroup();  // the app connects again with the same group: keep the positions and the last message
    return;
  }
  saveState();  // the old group's replay table, before it is swapped out
  taskENTER_CRITICAL(&bleMux);
  members.clear();  // other people
  taskEXIT_CRITICAL(&bleMux);
  memset(lockAt, 0, sizeof(lockAt));
  saveMembers();
  if (clearLabel) {
    groupLabel[0] = groupPin[0] = 0;  // core_group_join() sets these directly without redundant flash erases
    prefs.remove("glabel");
    prefs.remove("gpin");
  }
  if (!group || (memcmp(group, DEMO_GID, GID_LEN) == 0 && memcmp(group + GID_LEN, DEMO_KEY, 16) == 0)) {
    prefs.remove("group");
    useGroup(DEMO_GID, DEMO_KEY, true);
  } else {
    prefs.putBytes("group", group, GID_LEN + 16);
    useGroup(group, group + GID_LEN, false);
  }
  forgetState();
  askNames = true;
  nextNameAt = 0;
  soon(nextNameAt, random(1000, 3000));
  printGroup();
  drawScreen();
}

void printNames() {
  if (myName[0]) Serial.printf("NAME %s\n", myName);
  for (auto &f : members.friends)
    if (f.id[0]) Serial.printf("FRIEND %s %s\n", f.id, f.name);
  for (int i = 0; i < numPresets; i++) Serial.printf("PRESETTEXT %d %s\n", i + 1, presets[i]);
}

void defaultPresets() {
  memset(presets, 0, sizeof(presets));
  numPresets = sizeof(DEFAULT_PRESETS) / sizeof(DEFAULT_PRESETS[0]);
  for (int i = 0; i < numPresets; i++) strcpy(presets[i], DEFAULT_PRESETS[i]);
}

bool printable(const uint8_t *d, size_t n);

// Presets as text, one per line, joined by \n: 1 to 8 lines of 1 to 26 printable characters. Empty means the defaults.
bool parsePresets(const uint8_t *d, size_t n, char out[MAX_PRESETS][PRESET_LEN + 1], int &count) {
  memset(out, 0, MAX_PRESETS * (PRESET_LEN + 1));
  count = 0;
  for (size_t i = 0; i < n; count++) {
    size_t end = i;
    while (end < n && d[end] != '\n') end++;
    size_t len = end - i;
    if (count == MAX_PRESETS || len < 1 || len > PRESET_LEN || !printable(d + i, len)) return false;
    memcpy(out[count], d + i, len);
    i = end + 1;
  }
  return true;
}

// ---- Setup over Bluetooth LE ----
// The characteristics need an encrypted link (LE Secure Connections, Just Works pairing), and nothing is accepted
// before the client writes the code shown on the screen. The key can only be written, never read.
#define SETUP_SVC "424f0001-ceeb-4013-a183-aeb2de5dbed2"
#define UNLOCK_CHR "424f0002-ceeb-4013-a183-aeb2de5dbed2"
#define GROUP_CHR "424f0003-ceeb-4013-a183-aeb2de5dbed2"
#define NAME_CHR "424f0004-ceeb-4013-a183-aeb2de5dbed2"
#define FRIENDS_CHR "424f0005-ceeb-4013-a183-aeb2de5dbed2"
#define PRESETS_CHR "424f0006-ceeb-4013-a183-aeb2de5dbed2"
#define COLOR_CHR "424f0007-ceeb-4013-a183-aeb2de5dbed2"    // 3 bytes: red, green, blue
#define SECRET_CHR "424f0008-ceeb-4013-a183-aeb2de5dbed2"   // 16 bytes: sets the secret, or proves it to a lost board
#define LOCK_CHR "424f0009-ceeb-4013-a183-aeb2de5dbed2"     // board ID (4 characters) + tag (8 bytes): that board is lost
#define GATT_VERSION 3  // raise when characteristics are added or removed

enum {
  EV_UNLOCKED = 1, EV_WRONG = 2, EV_LOCKED = 4, EV_BAD = 8, EV_GROUP = 16, EV_NAME = 32, EV_FRIENDS = 64,
  EV_CLOSE = 128, EV_PRESETS = 256, EV_COLOR = 512, EV_SECRET = 1024, EV_LOCK = 2048, EV_FOUND = 4096
};
uint16_t bleEvents = 0;
uint8_t newGroup[GID_LEN + 16];
char newPresets[MAX_PRESETS][PRESET_LEN + 1];
int newPresetCount = 0;
Friend newFriends[MAX_FRIENDS];
char newName[NAME_LEN + 1];
uint32_t newColor = 0;
uint8_t newSecret[SECRET_LEN];
Lock newLock;
// Only the connection that wrote the right code may write, so a second client that connected earlier gets nothing.
volatile uint16_t unlockedConn = BLE_HS_CONN_HANDLE_NONE;
volatile bool wrote = false;
uint8_t wrongTries = 0;
NimBLEServer *bleServer;
NimBLECharacteristic *unlockChr, *groupChr, *nameChr, *friendsChr, *presetsChr, *colorChr, *secretChr, *lockChr;

void bleEvent(uint16_t ev) {
  taskENTER_CRITICAL(&bleMux);
  bleEvents |= ev;
  taskEXIT_CRITICAL(&bleMux);
}

bool printable(const uint8_t *d, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (d[i] < 0x20 || d[i] > 0x7E) return false;
  return true;
}

// Friends as text, one per line: "<ID 4 hex> <name 1-12 chars>", lines joined by \n. Empty means no friends.
bool parseFriends(const uint8_t *d, size_t n, Friend *out) {
  memset(out, 0, sizeof(Friend) * MAX_FRIENDS);
  for (size_t i = 0, count = 0; i < n; count++) {
    size_t end = i;
    while (end < n && d[end] != '\n') end++;
    size_t len = end - i;
    if (count == MAX_FRIENDS || len < 6 || len > 5 + NAME_LEN || d[i + 4] != ' ' || !printable(d + i + 5, len - 5))
      return false;
    for (int k = 0; k < 4; k++) {
      if (!isxdigit(d[i + k])) return false;
      out[count].id[k] = toupper(d[i + k]);
    }
    memcpy(out[count].name, d + i + 5, len - 5);
    i = end + 1;
  }
  return true;
}

struct SetupCallbacks : NimBLEServerCallbacks, NimBLECharacteristicCallbacks {
  void onConnect(NimBLEServer *server, NimBLEConnInfo &info) override {
    // The framework's sdkconfig sets 3 connections and overrides the build flag, so the limit of one is kept here.
    if (server->getConnectedCount() > 1) {
      server->disconnect(info.getConnHandle());
      return;
    }
    // Request fast BLE connection interval (7.5-15 ms) for rapid pairing & GATT setup writes.
    server->updateConnParams(info.getConnHandle(), 6, 12, 0, 200);
    wrote = false;
  }

  void onDisconnect(NimBLEServer *, NimBLEConnInfo &info, int) override {
    bool writer = info.getConnHandle() == unlockedConn;  // only the unlocked connection can have written
    if (writer) unlockedConn = BLE_HS_CONN_HANDLE_NONE;
    // A long read's follow-up parts skip onRead and send the stored value, so don't leave it for the next client.
    if (nameChr) nameChr->setValue("");
    if (friendsChr) friendsChr->setValue("");
    if (presetsChr) presetsChr->setValue("");
    if (colorChr) colorChr->setValue("");
    if (wrote && writer) bleEvent(EV_CLOSE);
  }

  // Like writes, reads wait for the code: before that they return nothing. On a lost board they also wait for the
  // secret.
  void onRead(NimBLECharacteristic *c, NimBLEConnInfo &info) override {
    bool mine = info.getConnHandle() == unlockedConn;
    if (c == unlockChr) {
      c->setValue((uint8_t)(!mine ? 0 : lostMode ? 2 : 1));   // 2: unlocked, but the board wants the secret first
    } else if (!mine || lostMode) {
      c->setValue("");
    } else if (c == nameChr) {
      c->setValue(myName);
    } else if (c == colorChr) {
      const uint8_t rgb[3] = {(uint8_t)(myColor >> 16), (uint8_t)(myColor >> 8), (uint8_t)myColor};
      c->setValue(rgb, sizeof(rgb));
    } else if (c == friendsChr) {
      String text;
      Friend copy[MAX_FRIENDS];
      taskENTER_CRITICAL(&bleMux);
      memcpy(copy, members.friends, sizeof(copy));
      taskEXIT_CRITICAL(&bleMux);
      for (auto &f : copy)
        if (f.id[0]) text += (text.length() ? "\n" : "") + String(f.id) + " " + f.name;
      c->setValue(text.c_str());
    } else if (c == presetsChr) {
      String text;
      for (int i = 0; i < numPresets; i++) text += (i ? "\n" : "") + String(presets[i]);
      c->setValue(text.c_str());
    }
  }

  void onWrite(NimBLECharacteristic *c, NimBLEConnInfo &info) override {
    NimBLEAttValue v = c->getValue();
    const uint8_t *d = v.data();
    size_t n = v.size();
    c->setValue((uint8_t)0);  // keep neither the code nor the key in the attribute
    if (!setupOpen) return;
    if (c == unlockChr) {
      char code[7];
      snprintf(code, sizeof(code), "%06lu", (unsigned long)setupCode);
      if (n == 6 && memcmp(d, code, 6) == 0 && wrongTries < SETUP_TRIES) {
        unlockedConn = info.getConnHandle();
        bleEvent(EV_UNLOCKED);
      } else {
        bleEvent(++wrongTries >= SETUP_TRIES ? EV_WRONG | EV_CLOSE : EV_WRONG);
      }
      return;
    }
    if (info.getConnHandle() != unlockedConn) return bleEvent(EV_LOCKED);
    if (c == secretChr && n == SECRET_LEN && lostMode) {
      // The finder can read the code on the screen, but only the owner's phone has the secret.
      if (!haveSecret || memcmp(d, secret, SECRET_LEN) == 0) {
        lostMode = false;   // the writes that follow are accepted right away; loop() saves it and tells the group
        bleEvent(EV_FOUND);
        wrote = true;
      } else {
        bleEvent(++wrongTries >= SETUP_TRIES ? EV_WRONG | EV_CLOSE : EV_WRONG);
      }
      return;
    }
    if (lostMode) return bleEvent(EV_LOCKED);
    Friend parsed[MAX_FRIENDS];
    char parsedPresets[MAX_PRESETS][PRESET_LEN + 1];
    int presetCount;
    if (c == groupChr && n == GID_LEN + 16) {
      taskENTER_CRITICAL(&bleMux);
      memcpy(newGroup, d, n);
      bleEvents |= EV_GROUP;
      taskEXIT_CRITICAL(&bleMux);
    } else if (c == nameChr && n <= NAME_LEN && printable(d, n)) {
      taskENTER_CRITICAL(&bleMux);
      memset(newName, 0, sizeof(newName));
      memcpy(newName, d, n);
      bleEvents |= EV_NAME;
      taskEXIT_CRITICAL(&bleMux);
    } else if (c == friendsChr && parseFriends(d, n, parsed)) {
      taskENTER_CRITICAL(&bleMux);
      memcpy(newFriends, parsed, sizeof(newFriends));
      bleEvents |= EV_FRIENDS;
      taskEXIT_CRITICAL(&bleMux);
    } else if (c == colorChr && n == 3) {
      taskENTER_CRITICAL(&bleMux);
      newColor = (uint32_t)d[0] << 16 | d[1] << 8 | d[2];
      bleEvents |= EV_COLOR;
      taskEXIT_CRITICAL(&bleMux);
    } else if (c == secretChr && n == SECRET_LEN) {
      taskENTER_CRITICAL(&bleMux);
      memcpy(newSecret, d, n);
      bleEvents |= EV_SECRET;
      taskEXIT_CRITICAL(&bleMux);
    } else if (c == lockChr && n == 4 + LOCK_TAG_LEN && isxdigit(d[0]) && isxdigit(d[1]) && isxdigit(d[2]) &&
               isxdigit(d[3])) {
      taskENTER_CRITICAL(&bleMux);
      memset(&newLock, 0, sizeof(newLock));
      for (int k = 0; k < 4; k++) newLock.id[k] = toupper(d[k]);
      memcpy(newLock.tag, d + 4, LOCK_TAG_LEN);
      bleEvents |= EV_LOCK;
      taskEXIT_CRITICAL(&bleMux);
    } else if (c == presetsChr && parsePresets(d, n, parsedPresets, presetCount)) {
      taskENTER_CRITICAL(&bleMux);  // loop() draws and sends presets, so it swaps them in itself
      memcpy(newPresets, parsedPresets, sizeof(newPresets));
      newPresetCount = presetCount;
      bleEvents |= EV_PRESETS;
      taskEXIT_CRITICAL(&bleMux);
    } else {
      return bleEvent(EV_BAD);
    }
    wrote = true;
  }
} setupCallbacks;

// Bluetooth runs only while the setup window is open: the controller (and ~50 KB of heap) is off the rest of
// the time. The GATT table is built the same way every time, so its handles never change and paired clients'
// caches stay valid; bonds live in NVS and survive deinit.
static bool bleUp = false;
static uint32_t bleDeinitAt = 0;   // closeSetup(): stop the stack once the client has gone (0: not pending)

void initBle() {
  if (bleUp) return;
  const uint32_t t0 = millis();
  if (!NimBLEDevice::init(bleName)) {
    Serial.println("ERR ble init");
    return;
  }
  NimBLEDevice::setMTU(256);  // fit friends & presets in a single ATT write instead of 20-byte chunks
  NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, no MITM protection (Just Works), Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  bleServer = NimBLEDevice::createServer();
  if (!bleServer) {
    Serial.println("ERR ble server");
    NimBLEDevice::deinit(true);
    return;
  }
  bleServer->setCallbacks(&setupCallbacks, false);
  bleServer->advertiseOnDisconnect(false);  // serviceSetup() decides
  NimBLEService *svc = bleServer->createService(SETUP_SVC);
  const uint32_t R = NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC;
  const uint32_t W = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC;
  unlockChr = svc->createCharacteristic(UNLOCK_CHR, R | W, 6);
  groupChr = svc->createCharacteristic(GROUP_CHR, W, GID_LEN + 16);
  nameChr = svc->createCharacteristic(NAME_CHR, R | W, NAME_LEN);
  friendsChr = svc->createCharacteristic(FRIENDS_CHR, R | W, MAX_FRIENDS * (6 + NAME_LEN));
  presetsChr = svc->createCharacteristic(PRESETS_CHR, R | W, MAX_PRESETS * (PRESET_LEN + 1));
  colorChr = svc->createCharacteristic(COLOR_CHR, R | W, 3);
  secretChr = svc->createCharacteristic(SECRET_CHR, W, SECRET_LEN);
  lockChr = svc->createCharacteristic(LOCK_CHR, W, 4 + LOCK_TAG_LEN);
  for (auto c : {unlockChr, groupChr, nameChr, friendsChr, presetsChr, colorChr, secretChr, lockChr})
    c->setCallbacks(&setupCallbacks);
  bleServer->start();
  // Phones and Macs cache the characteristics of a board they paired with. When this firmware changes them, tell
  // paired clients once: the indication is kept for each of them and sent when it connects again.
  if (prefs.getUChar("gattv", 1) != GATT_VERSION) {
    bleServer->sendServiceChangedIndication();
    prefs.putUChar("gattv", GATT_VERSION);
  }
  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  adv->setName(bleName);
  adv->addServiceUUID(SETUP_SVC);  // doesn't fit next to the name, so it goes in the scan response
  adv->enableScanResponse(true);
  bleUp = true;
  Serial.printf("# ble: on (%lu ms)\n", (unsigned long)(millis() - t0));
}

void deinitBle() {
  if (!bleUp) return;
  NimBLEDevice::deinit(true);   // stops the host, disables + deinits the controller, deletes server/services
  bleServer = nullptr;
  unlockChr = groupChr = nameChr = friendsChr = presetsChr = colorChr = secretChr = lockChr = nullptr;
  bleUp = false;
  bleDeinitAt = 0;
  Serial.printf("# ble: off\n");
}

// After closeSetup(): give the client a moment to disconnect, then switch the stack off.
void serviceBle() {
  if (setupOpen || !bleUp || !bleDeinitAt) return;
  const uint32_t age = millis() - bleDeinitAt;
  if ((age >= 300 && (!bleServer || bleServer->getConnectedCount() == 0)) || age >= 3000) deinitBle();
}

// Opens the window, or keeps it open for another 2 minutes. Advertising starts in serviceSetup().
void openSetup() {
  bleDeinitAt = 0;
  initBle();
  if (!bleUp) return;
  if (!setupOpen) {
    setupCode = esp_random() % 1000000;
    taskENTER_CRITICAL(&bleMux);
    bleEvents = 0;
    taskEXIT_CRITICAL(&bleMux);
    wrongTries = 0;
    unlockedConn = BLE_HS_CONN_HANDLE_NONE;
    wrote = false;
    setupOpen = true;
  }
  setupUntil = millis() + SETUP_OPEN_MS;
  power_hold(POWER_HOLD_SETUP, true);
  power_note_activity(PowerWake::SETUP);
  Serial.printf("SETUP open\n");
  drawScreen();
}

void closeSetup() {
  if (!setupOpen) return;
  setupOpen = false;
  unlockedConn = BLE_HS_CONN_HANDLE_NONE;
  if (bleUp) {
    NimBLEDevice::stopAdvertising();
    for (uint16_t h : bleServer->getPeerDevices()) bleServer->disconnect(h);
    bleDeinitAt = millis() | 1;
  }
  power_hold(POWER_HOLD_SETUP, false);
  Serial.printf("SETUP closed\n");
  drawScreen();
}

void serviceSetup() {
  if (!setupOpen) return;
  uint16_t ev;
  uint8_t group[GID_LEN + 16];
  Friend list[MAX_FRIENDS];
  Lock lock;
  taskENTER_CRITICAL(&bleMux);
  ev = bleEvents;
  bleEvents = 0;
  memcpy(group, newGroup, sizeof(group));
  memcpy(list, newFriends, sizeof(list));
  lock = newLock;
  if (ev & EV_NAME) memcpy(myName, newName, sizeof(myName));
  if (ev & EV_COLOR) myColor = newColor;
  if (ev & EV_SECRET) memcpy(secret, newSecret, sizeof(secret));
  if (ev & EV_PRESETS) {
    memcpy(presets, newPresets, sizeof(presets));
    numPresets = newPresetCount;
  }
  taskEXIT_CRITICAL(&bleMux);
  if (ev) drawScreen();
  if (ev & EV_UNLOCKED) Serial.printf("SETUP unlocked\n");
  if (ev & EV_WRONG) Serial.printf("SETUP wrong code\n");
  if (ev & EV_LOCKED) Serial.printf("SETUP locked\n");
  if (ev & EV_BAD) Serial.printf("SETUP bad value\n");
  if (ev & EV_FOUND) {
    lostMode = true;   // the Bluetooth task already opened it; setLost() does the rest
    setLost(false);
  }
  if (ev & EV_GROUP) setGroup(group);
  if (ev & EV_NAME) prefs.putString("name", myName);
  if (ev & EV_COLOR) prefs.putUInt("color", myColor);
  if (ev & EV_SECRET) {
    prefs.putBytes("secret", secret, sizeof(secret));
    haveSecret = true;
  }
  if (ev & EV_FRIENDS) {
    taskENTER_CRITICAL(&bleMux);
    members.replace(list);
    taskEXIT_CRITICAL(&bleMux);
    saveMembers();
  }
  if (ev & (EV_NAME | EV_COLOR)) soon(nextNameAt, 1000);
  if ((ev & EV_LOCK) && strcmp(lock.id, myId) != 0) {
    members.addLock(lock.id, lock.tag);
    saveMembers();
    const Lock *l = members.lockFor(lock.id);
    if (!l->confirmed) soon(lockAt[l - members.locks], 100);   // now, and again each time we hear it
  }
  if (ev & EV_PRESETS) {
    if (!numPresets) {
      defaultPresets();
      prefs.remove("presets");
    } else {
      prefs.putBytes("presets", presets, sizeof(presets));
    }
  }
  if (ev & (EV_NAME | EV_COLOR | EV_FRIENDS | EV_PRESETS)) {
    printNames();
    drawScreen();
  }
  if ((ev & EV_CLOSE) && !(ev & EV_WRONG)) setupDone = true;  // the app wrote and disconnected
  if ((ev & EV_CLOSE) || (int32_t)(millis() - setupUntil) >= 0) closeSetup();
  else if (bleUp && bleServer && !bleServer->getConnectedCount() && !NimBLEDevice::getAdvertising()->isAdvertising())
    NimBLEDevice::startAdvertising();
}

void sendFindMe() {
  char pkt[16];
  int k = snprintf(pkt, sizeof(pkt), "F %s", myId);
  if (k > 0) transmit(pkt, (size_t)k);
  Serial.printf("FINDSENT\n");
}

uint8_t accelRead(uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(accelAddr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  return Wire.requestFrom(accelAddr, n) == n ? Wire.readBytes(buf, n) : 0;
}

void accelWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(accelAddr);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

// The GY-291 answers on 0x53 when SDO is low or unconnected, 0x1D when SDO is high.
void accelBegin() {
  for (uint8_t addr : {0x53, 0x1D}) {
    accelAddr = addr;
    uint8_t id = 0;
    if (accelRead(0x00, &id, 1) == 1 && id == 0xE5) {  // DEVID
      accelWrite(0x31, 0x08);                           // DATA_FORMAT: full resolution, +-2 g, 256 per g
      accelWrite(0x2C, 0x17);                           // BW_RATE: low-power mode, 12.5 Hz (~34 uA instead of 140 uA)
      accelWrite(0x2D, 0x08);                           // POWER_CTL: measure
      Serial.printf("# tilt sensor ADXL345 at 0x%02X\n", addr);
      return;
    }
  }
  accelAddr = 0;
}

// Prints TILT with the acceleration in g and the tilt in degrees. Flat on a table, screen up, reads about 0 0 1 0 0.
void printTilt() {
  uint8_t b[6];
  if (!accelAddr || accelRead(0x32, b, 6) != 6) {
    Serial.printf("TILT none\n");
    return;
  }
  float x = (int16_t)(b[0] | b[1] << 8) / 256.0f;
  float y = (int16_t)(b[2] | b[3] << 8) / 256.0f;
  float z = (int16_t)(b[4] | b[5] << 8) / 256.0f;
  float pitch = atan2f(-x, sqrtf(y * y + z * z)) * RAD_TO_DEG;
  float roll = atan2f(y, z) * RAD_TO_DEG;
  Serial.printf("TILT %.2f %.2f %.2f %.0f %.0f\n", x, y, z, pitch, roll);
}

void handleSerial(const String &line) {
  char from[5] = "";
  unsigned n = 0;
  int textAt = 0;
  // A lost board tells a finder with a computer nothing, and can't be taken out of its group.
  if (lostMode && !line.startsWith("SETUP ")) {
    Serial.printf("ID %s\nLOST on\n", myId);
    return;
  }
  if (line == "INFO") {
    Serial.printf("ID %s\n", myId);
    // is the GNSS chip talking at all? 0 chars = no power or no UART; bad sentences = wrong baud rate
    Serial.printf("GNSS %lu chars, %lu sentences ok, %lu bad, %d sats\n", (unsigned long)gps.charsProcessed(),
                  (unsigned long)gps.passedChecksum(), (unsigned long)gps.failedChecksum(),
                  gps.satellites.isValid() ? (int)gps.satellites.value() : -1);
    printGroup();
    printNames();
    printLast();
  } else if (line == "RECAL") {
    Preferences calp;
    calp.begin("touchcal", false);
    calp.clear();
    calp.end();
    Serial.println("# touch: calibration cleared, restarting...");
    delay(50);
    ESP.restart();
  } else if (line == "TILT") {
    if (!accelAddr) accelBegin();
    printTilt();
  } else if (line == "SETUP on") {
    openSetup();
  } else if (line == "SETUP off") {
    closeSetup();
  } else if (line == "SETUP code") {
    // Serial access means physical access, so printing the code here gives nothing away. For automated tests.
    if (setupOpen) Serial.printf("SETUP code %06lu\n", (unsigned long)setupCode);
    else Serial.printf("ERR setup closed\n");
  } else if (line == "SNIFF on" || line == "SNIFF off") {
    sniff = line == "SNIFF on";
  } else if (line.startsWith("RAWTX ")) {
    uint8_t frame[256];
    size_t len = (line.length() - 6) / 2;
    if (len == 0 || len > sizeof(frame) || !fromHex(line.c_str() + 6, frame, len)) {
      Serial.printf("ERR bad frame\n");
      return;
    }
    sendFrame(frame, len);
  } else if (line == "TEST" || line.startsWith("TEST ")) {
    // Test message to the demo group: switches to the demo group, sends the text (or "Test van <ID>")
    // like a message typed on the board, so it also shows in Berichten. Other boards on the demo group
    // show it, and this board prints DELIVERED/FAILED for it.
    if (!demoGroup) setGroup(nullptr);
    String text = line.length() > 5 ? line.substring(5) : String("Test van ") + myId;
    text.trim();
    if (!text.length()) text = String("Test van ") + myId;
    if (sendOwn(text.c_str())) {
      sentElsewhere = true;
      Serial.printf("TEST sent on the demo group: %s\n", text.c_str());
    } else {
      Serial.printf("ERR outbox full, try again\n");
    }
  } else if (line.startsWith("GROUP ")) {
    char idHex[9], keyHex[33];
    uint8_t group[GID_LEN + 16];
    int end = 0;
    if (line == "GROUP demo")
      setGroup(nullptr);
    else if (sscanf(line.c_str(), "GROUP %8s %32s%n", idHex, keyHex, &end) == 2 && end == (int)line.length() &&
             fromHex(idHex, group, GID_LEN) && fromHex(keyHex, group + GID_LEN, 16))
      setGroup(group);
    else
      Serial.printf("ERR bad group\n");
  } else if (sscanf(line.c_str(), "SEND %u %n", &n, &textAt) == 1 && textAt > 0) {
    String text = line.substring(textAt);
    if (text.length() > MAX_TEXT) {
      Serial.printf("ERR text too long %u\n", n);
      return;
    }
    for (auto &p : outbox) {
      if (!p.active) {
        p = {true, n, 0, millis(), text};
        return;
      }
    }
    Serial.printf("ERR outbox full %u\n", n);
  } else if (sscanf(line.c_str(), "READ %4s %u", from, &n) == 2) {
    char pkt[32];
    int k = snprintf(pkt, sizeof(pkt), "R %s %s %u", myId, from, n);
    if (k > 0) transmit(pkt, (size_t)k);
  } else if (line == "FINDME") {
    sendFindMe();
  } else if (line == "SETPOS off") {
    simPos = false;
  } else if (line.startsWith("SETPOS ")) {
    char *end;
    double lat = strtod(line.c_str() + 7, &end), lon = strtod(end, nullptr);
    if (lat < -90 || lat > 90 || lon < -180 || lon > 180 || (lat == 0 && lon == 0)) {
      Serial.printf("ERR bad position\n");
      return;
    }
    simPos = true;
    simLat = lat;
    simLon = lon;
    nextPosAt = millis();
  } else if (line.length() && !core_serial_extra(line.c_str())) {
    Serial.printf("ERR unknown command\n");
  }
}

// ---- GNSS power (policy from hal/power: PWR GPS always|duty|off) ----
// The UC6580 has no documented software standby command (Unicore's NMEA set has $CFGSYS/$CFGMSG/$RESET, and
// Meshtastic implements no UC6580 sleep either), so the only proven way to stop it on this board is VEXT
// (GPIO 3), which also powers the GNSS LNA and the built-in TFT. Per Meshtastic's variant notes VEXT feeds the
// UC6580's V_DET, VDD_IO and DCDC_IN, not its backup supply, so a hot start should survive; the measured time
// to fix after every power-up is in PWR STAT ("ttff") to confirm it on the real board.
// $CFGSYS restarts the receiver, so it goes once per boot. The NMEA trimming after it (GSV, GSA and the TXT
// notices off: TinyGPS++ only needs RMC + GGA) is the same set Meshtastic sends, repeated after each power-up.
enum : uint8_t { GNSS_CONT = 0, GNSS_SEARCH = 1, GNSS_OFF = 2 };
static const char *const GNSS_TRIM[] = {"$CFGMSG,0,3,0\r\n", "$CFGMSG,0,2,0\r\n", "$CFGMSG,6,0,0\r\n",
                                        "$CFGMSG,6,1,0\r\n"};
static bool gnssRunning = false;   // VEXT on, UART up, out of reset
static bool gnssInReset = false;   // VEXT on but held in reset (PWR GPS off while the screen is on)
static bool gnssSysSent = false;
static bool gnssTtffPending = false;
static uint8_t gnssPhase = GNSS_CONT, gnssCfgStep = 0;
static uint32_t gnssOnAt = 0, gnssCharsAtOn = 0, gnssCfgAt = 0, gnssGoodSince = 0, gnssSearchAt = 0;
static uint32_t gnssOffAt = 0, gnssOffUntil = 0, gnssOnTotalMs = 0, gnssTtffMs = 0;

static void gnssRun() {
  if (gnssRunning) return;
  pinMode(GNSS_RST, OUTPUT);
  digitalWrite(GNSS_RST, HIGH);
  gnssSerial.setRxBufferSize(1024);
  gnssSerial.begin(115200, SERIAL_8N1, GNSS_RX, GNSS_TX);
  gnssRunning = true;
  gnssInReset = false;
  gnssOnAt = millis();
  gnssCharsAtOn = gps.charsProcessed();
  gnssCfgStep = 0;
  gnssCfgAt = 0;
  gnssGoodSince = 0;
  gnssTtffPending = true;
}

// powerGoesOff: VEXT is about to drop, so no pin may stay high (it would feed the chip through its pins).
// Otherwise the GNSS is held in reset with VEXT on.
static void gnssHalt(bool powerGoesOff) {
  if (gnssRunning) {
    gnssOnTotalMs += millis() - gnssOnAt;
    gnssSerial.end();
    gnssRunning = false;
  }
  pinMode(GNSS_TX, INPUT);   // our TX idles high
  if (powerGoesOff) {
    pinMode(GNSS_RST, INPUT);
    gnssInReset = false;
  } else {
    pinMode(GNSS_RST, OUTPUT);
    digitalWrite(GNSS_RST, LOW);
    gnssInReset = true;
  }
}

static bool isMoving() { return motionAt && millis() - motionAt < STILL_AFTER_MS; }

// Standing still with the GNSS duty cycled or off: a good fix stays our position for STILL_FIX_MAX_MS as long
// as the ADXL345 saw no motion since. With the GNSS always on, KEEP_FIX_MS applies unchanged.
bool stillFixOk(uint32_t now) {
  if (!accelAddr || !fixAt || power_gps_policy() == GpsPolicy::ALWAYS) return false;
  if (motionAt && (int32_t)(motionAt - fixAt) >= 0) return false;   // moved since the fix
  return (int32_t)(now - fixAt) < STILL_FIX_MAX_MS;
}

static uint32_t posInterval() {
  const PowerMode m = power_mode();
  if (m == PowerMode::PERF || isMoving()) return POS_EVERY_MS;
  return m == PowerMode::ULTRA ? POS_STILL_ULTRA_MS : POS_STILL_BAL_MS;
}

// Motion from the ADXL345 (change between two samples) and from GPS speed.
static void serviceMotion() {
  static float last[3];
  static bool have = false;
  static uint32_t sampleAt = 0;
  const uint32_t now = millis();
  if (now - sampleAt < (power_is_sleeping() ? MOTION_SAMPLE_SLEEP_MS : MOTION_SAMPLE_MS)) return;
  sampleAt = now;
  const bool wasMoving = isMoving();
  uint8_t b[6];
  if (accelAddr && accelRead(0x32, b, 6) == 6) {
    const float a[3] = {(int16_t)(b[0] | b[1] << 8) / 256.0f, (int16_t)(b[2] | b[3] << 8) / 256.0f,
                        (int16_t)(b[4] | b[5] << 8) / 256.0f};
    if (have && fabsf(a[0] - last[0]) + fabsf(a[1] - last[1]) + fabsf(a[2] - last[2]) > MOTION_G) motionAt = now | 1;
    memcpy(last, a, sizeof(last));
    have = true;
  }
  if (gnssRunning && gps.speed.isValid() && gps.speed.age() < 3000 && gps.speed.kmph() > WALKING_KMH)
    motionAt = now | 1;
  // Started walking: tell the others soon instead of after the slow standing-still interval.
  if (!wasMoving && isMoving() && (int32_t)(nextPosAt - (now + 1000)) > 0) nextPosAt = now + 1000;
}

static void gnssDutyOff(uint32_t now, uint32_t offMs) {
  gnssHalt(true);
  if (!power_vext_set(false)) {   // refused (screen woke, built-in on): keep searching/tracking
    gnssRun();
    return;
  }
  gnssPhase = GNSS_OFF;
  gnssOffAt = now;
  gnssOffUntil = now + offMs;
}

static void serviceGnssPower() {
  const uint32_t now = millis();
  if (gnssRunning) {
    // A good fix that arrived after this power-up (its age is younger than the power-up).
    const bool good = gps.location.isValid() && gps.location.age() < 2000 && gps.location.age() < now - gnssOnAt &&
                      gps.hdop.isValid() && gps.hdop.hdop() <= MAX_HDOP;
    if (good) {
      if (!gnssGoodSince) gnssGoodSince = now | 1;
      if (gnssTtffPending) {
        gnssTtffMs = now - gnssOnAt;
        gnssTtffPending = false;
        Serial.printf("# gnss: good fix %lu ms after power-up\n", (unsigned long)gnssTtffMs);
      }
    } else {
      gnssGoodSince = 0;
    }
    // Configure once it talks, so it has finished starting up.
    if (gnssCfgStep <= 4 && gps.charsProcessed() > gnssCharsAtOn && (int32_t)(now - gnssCfgAt) >= 0) {
      if (gnssCfgStep == 0) {
        if (!gnssSysSent) {
          gnssSerial.print(GNSS_CONFIG);
          gnssSysSent = true;
          gnssCfgAt = now + 750;   // it restarts itself to apply this
        }
      } else {
        gnssSerial.print(GNSS_TRIM[gnssCfgStep - 1]);
        gnssCfgAt = now + 250;
      }
      gnssCfgStep++;
    }
  }

  const bool vext = power_vext_on();
  if (!vext && (gnssRunning || gnssInReset)) gnssHalt(true);   // cut elsewhere (battery cut-off)
  const GpsPolicy pol = power_gps_policy();
  const bool asleep = power_is_sleeping();

  if (pol == GpsPolicy::ALWAYS || (pol == GpsPolicy::DUTY && (!asleep || !power_vext_can_gate()) &&
                                   gnssPhase != GNSS_OFF)) {
    gnssPhase = GNSS_CONT;
    if (!vext) power_vext_set(true);   // core_vext_changed() starts the GNSS
    else if (!gnssRunning) gnssRun();
    return;
  }
  if (pol == GpsPolicy::OFF) {
    gnssPhase = GNSS_OFF;
    if (asleep && vext && power_vext_can_gate()) {
      gnssHalt(true);
      power_vext_set(false);
    } else if (vext && !gnssInReset) {
      gnssHalt(false);   // screen on: VEXT stays (built-in TFT, shared SPI), the GNSS waits in reset
    }
    return;
  }

  // DUTY while the screen sleeps: search until a settled good fix, send it, switch off, look again later.
  switch (gnssPhase) {
    case GNSS_CONT:
      gnssPhase = GNSS_SEARCH;
      gnssSearchAt = gnssRunning ? gnssOnAt : now;
      if (!gnssRunning) vext ? gnssRun() : (void)power_vext_set(true);
      break;
    case GNSS_SEARCH:
      if (!gnssRunning) {
        vext ? gnssRun() : (void)power_vext_set(true);
        gnssSearchAt = now;
      } else if (gnssGoodSince && now - gnssGoodSince >= GNSS_GOOD_HOLD_MS) {
        double la, lo;
        ownPos(la, lo);    // takes the settled fix into fixLat/fixLon/fixAt
        nextPosAt = now;   // serviceLocation() sends it right after this, before it goes stale
        gnssDutyOff(now, isMoving() ? GNSS_OFF_MOVING_MS : accelAddr ? GNSS_OFF_STILL_ACCEL_MS : GNSS_OFF_STILL_MS);
      } else if (now - gnssSearchAt >= GNSS_MAX_SEARCH_MS) {
        Serial.printf("# gnss: no fix in %lu s, retry later\n", (unsigned long)(GNSS_MAX_SEARCH_MS / 1000));
        gnssDutyOff(now, GNSS_OFF_NOFIX_MS);
      }
      break;
    case GNSS_OFF:
      if (vext) {   // the screen woke and went back to sleep: VEXT is on again
        gnssPhase = GNSS_SEARCH;
        gnssSearchAt = now;
        gnssRun();
        break;
      }
      // Moving again: look sooner than the standing-still off time.
      if (motionAt && (int32_t)(motionAt - gnssOffAt) > 0 &&
          (int32_t)(gnssOffUntil - (gnssOffAt + GNSS_OFF_MOVING_MS)) > 0)
        gnssOffUntil = gnssOffAt + GNSS_OFF_MOVING_MS;
      if ((int32_t)(now - gnssOffUntil) >= 0) {
        gnssPhase = GNSS_SEARCH;
        gnssSearchAt = now;
        power_vext_set(true);   // core_vext_changed() starts the GNSS
      }
      break;
  }
}

void core_begin() {
  pinMode(VEXT_EN, OUTPUT);
  if (digitalRead(VEXT_EN) != HIGH) {
    digitalWrite(VEXT_EN, HIGH);
    delay(20);
  }

  uint64_t mac = ESP.getEfuseMac();
  snprintf(myId, sizeof(myId), "%02X%02X", (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  snprintf(bleName, sizeof(bleName), "Vindje-%s", myId);   // Bluetooth itself starts with the setup window

  loraSpi.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);
  // 8 args: preamble 8, TCXO 1.8 V, useRegulatorLDO = false -> the SX1262's DC-DC regulator (RX ~4.6 mA
  // instead of ~8.6 mA with the LDO).
  int state = radio.begin(FREQ_MHZ, BW_KHZ, SF, CR, SYNC_WORD, TX_DBM, 8, 1.8);
  if (state == RADIOLIB_ERR_NONE) state = radio.setDio2AsRfSwitch(true);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("ERR radio init %d\n", state);
    radioOk = false;  // the screen still works; messages can't go out
  }
  Serial.printf("# radio %.3f MHz SF%d BW%.0f %d dBm\n", FREQ_MHZ, SF, BW_KHZ, TX_DBM);

  gnssRun();
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Wire.begin(ACCEL_SDA, ACCEL_SCL, 400000);
  Wire.setTimeOut(5);  // fast probe when no tilt sensor is attached
  accelBegin();
  Serial.printf("ID %s\n", myId);

  mbedtls_gcm_init(&gcm);
  prefs.begin("lora");
  uint8_t group[GID_LEN + 16];
  if (prefs.getBytesLength("group") == sizeof(group) && prefs.getBytes("group", group, sizeof(group)) == sizeof(group))
    useGroup(group, group + GID_LEN, false);
  else
    useGroup(DEMO_GID, DEMO_KEY, true);
  restoreState();
  prefs.getString("name", myName, sizeof(myName));
  prefs.getString("glabel", groupLabel, sizeof(groupLabel));
  prefs.getString("gpin", groupPin, sizeof(groupPin));
  if (prefs.getBytesLength("friends") == sizeof(members.friends))
    prefs.getBytes("friends", members.friends, sizeof(members.friends));
  if (prefs.getBytesLength("locks") == sizeof(members.locks))
    prefs.getBytes("locks", members.locks, sizeof(members.locks));
  myColor = prefs.getUInt("color", 0);
  haveSecret = prefs.getBytesLength("secret") == SECRET_LEN && prefs.getBytes("secret", secret, SECRET_LEN) == SECRET_LEN;
  lostMode = prefs.getBool("lost", false);
  nextNameAt = (millis() + random(3000, 6000)) | 1;
  defaultPresets();
  if (prefs.getBytesLength("presets") == sizeof(presets)) {
    prefs.getBytes("presets", presets, sizeof(presets));
    numPresets = 0;
    while (numPresets < MAX_PRESETS && presets[numPresets][0]) numPresets++;
    if (!numPresets) defaultPresets();
  }
  if (!lostMode) {
    printGroup();
    printNames();
    printLast();
  }
  txCtr = txCtrEnd = prefs.getUInt("ctr", 0);  // the first transmit reserves the next block

  if (radioOk) {
    radioTxQ = xQueueCreate(8, sizeof(RadioTxItem));
    radioRxQ = xQueueCreate(8, sizeof(RadioRxItem));
    radioLock = xSemaphoreCreateMutex();
    radio.startReceive();   // continuous RX: messages arrive at any time, no duty-cycled listening
    xTaskCreatePinnedToCore(radioTask, "lora_radio", 4096, nullptr, 5, &radioTaskHandle, 0);
    radio.setDio1Action(onDio1);
    if (digitalRead(LORA_DIO1) == HIGH) xTaskNotify(radioTaskHandle, RADIO_NOTIFY_DIO1, eSetBits);
  }
  randomSeed(esp_random());
  drawScreen();
}

void serviceOutbox();

void serviceLocation() {
  int avail = gnssRunning ? gnssSerial.available() : 0;
  if (avail > 0) {
    uint8_t buf[128];
    while (avail > 0) {
      int n = gnssSerial.read(buf, avail > (int)sizeof(buf) ? (int)sizeof(buf) : avail);
      if (n <= 0) break;
      for (int i = 0; i < n; i++) gps.encode((char)buf[i]);
      avail -= n;
    }
  }

  // USER button: holding it 3 seconds opens the Bluetooth setup window (the app tells users to do this).
  // Short presses only wake the screen: the touch screen has the screens and the send buttons.
  static bool setupHeld = false;
  bool down = digitalRead(BUTTON_PIN) == LOW;
  if (down && !buttonDownAt) {
    buttonDownAt = millis() | 1;
    power_note_activity(PowerWake::BUTTON);
  }
  if (down && !setupHeld && millis() - buttonDownAt >= SETUP_PRESS_MS) {
    setupHeld = true;
    openSetup();
  }
  if (!down && buttonDownAt) {
    setupHeld = false;
    buttonDownAt = 0;
  }

  bool flashing = (int32_t)(millis() - flashUntil) < 0;
  digitalWrite(LED_PIN, flashing && (millis() / 150) % 2);
  static bool wasFlashing = false;
  if (wasFlashing != flashing) {
    drawScreen();
    power_hold(POWER_HOLD_FINDME, flashing);   // the screen stays lit while someone is looking for you
  }
  wasFlashing = flashing;

  double lat, lon;
  int own = ownPos(lat, lon);
  // Real positions also go out on the demo group, for testing. Its key is public: anyone can read them there.
  if (own && (int32_t)(millis() - nextPosAt) >= 0) {
    char pkt[48];
    int k = snprintf(pkt, sizeof(pkt), "P %s %.6f %.6f%s", myId, lat, lon, lostMode ? " L" : "");
    if (k > 0) transmit(pkt, (size_t)k);
    nextPosAt = millis() + posInterval() + random(0, 3000);   // 15 s moving, 40/55 s standing still
  }

  if ((int32_t)(millis() - nextReportAt) < 0) return;
  nextReportAt = millis() + REPORT_EVERY_MS;
  if (lostMode) return;
  Serial.printf("GPS %d %lu %.6f %.6f %.1f %.0f %.1f\n", own, gps.satellites.isValid() ? gps.satellites.value() : 0,
                own ? lat : 0, own ? lon : 0, own == 1 ? gps.speed.kmph() : 0, own == 1 ? gps.course.deg() : 0,
                gps.hdop.isValid() ? gps.hdop.hdop() : 0);
  for (auto &p : peers) {
    if (!p.used) continue;
    double dist = own ? TinyGPSPlus::distanceBetween(lat, lon, p.lat, p.lon) : -1;
    double bearing = own ? TinyGPSPlus::courseTo(lat, lon, p.lat, p.lon) : -1;
    long age = p.restored ? -1 : (millis() - p.at) / 1000;
    Serial.printf("PEER %s %.6f %.6f %ld %.0f %.0f %.0f %.1f\n", p.id, p.lat, p.lon, age, dist, bearing, p.rssi,
                  p.snr);
  }
  if (accelAddr) printTilt();
  drawScreen();  // distances and ages changed
}

void core_loop() {
  if (Serial.available()) power_note_activity(PowerWake::SERIAL_IO);   // keeps the CPU out of light sleep
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      serialLine.trim();
      handleSerial(serialLine);
      serialLine = "";
    } else if (serialLine.length() < 6 + 2 * 255) {  // room for RAWTX of a whole frame
      serialLine += c;
    }
  }

  RadioRxItem rx;
  while (radioRxQ && xQueueReceive(radioRxQ, &rx, 0) == pdTRUE) {
    pktRssi = rx.rssi;
    pktSnr = rx.snr;
    if (rx.state == RADIOLIB_ERR_NONE) receiveFrame(rx.frame, rx.len);
    else if (rx.state != RADIOLIB_ERR_CRC_MISMATCH) Serial.printf("ERR radio rx %d\n", rx.state);
  }

  serviceAcks();
  serviceMotion();
  serviceGnssPower();
  serviceLocation();
  serviceOutbox();
  serviceMembers();
  serviceSetup();
  serviceBle();
  const uint32_t saveAge = millis() - savedAt;
  if ((peersDirty || sendersDirty) &&
      ((saveAge >= SAVE_EVERY_MS && !display_touch_busy()) || saveAge >= SAVE_MAX_DEFER_MS))
    saveState();
}

void serviceOutbox() {
  // One message in flight at a time, oldest first, so messages arrive in order.
  Pending *next = nullptr;
  for (auto &p : outbox) {
    if (!p.active) continue;
    if (p.tries > 0) { next = &p; break; }
    if (!next || (int32_t)(p.nextAt - next->nextAt) < 0) next = &p;
  }
  if (!next || (int32_t)(millis() - next->nextAt) < 0) return;
  if (next->tries == TRIES) {
    failMessage(*next);
    drawScreen();
    return;
  }
  char pkt[220];
  int k = snprintf(pkt, sizeof(pkt), "M %s %u %s", myId, next->n, next->text.c_str());
  if (k > 0) transmit(pkt, (size_t)k < sizeof(pkt) ? (size_t)k : sizeof(pkt) - 1);
  if (next->tries++ == 0) {
    Serial.printf("SENT %u\n", next->n);
    sentCount++;
    drawScreen();
  }
  next->nextAt = millis() + ACK_WAIT_MS + random(0, 500);
}

// ============================================================================
// core.h: what the touch UI reads and does. Everything runs in loop()'s task.
// ============================================================================

uint32_t core_revision() { return revision; }
__attribute__((weak)) bool core_serial_extra(const char *) { return false; }
const char *core_id() { return myId; }
const char *core_ble_name() { return bleName; }
const char *core_name() { return myName; }

void core_set_name(const char *name) {
  char clean[NAME_LEN + 1] = "";
  size_t n = 0;
  for (const char *c = name; *c && n < NAME_LEN; c++)
    if (*c >= 0x20 && *c < 0x7f) clean[n++] = *c;  // the app and the radio only take printable ASCII
  clean[n] = 0;
  if (strcmp(clean, myName) == 0) return;
  strcpy(myName, clean);
  prefs.putString("name", myName);
  soon(nextNameAt, 1000);
  printNames();
  drawScreen();
}

uint32_t core_color() { return myColor; }

void core_set_color(uint32_t rgb) {
  if (rgb == myColor) return;
  myColor = rgb;
  prefs.putUInt("color", myColor);
  soon(nextNameAt, 1000);
  drawScreen();
}

bool core_is_lost() { return lostMode; }

bool core_take_lost_news(char name[CORE_NAME_LEN + 1], bool *found) {
  if (!lostNewsId[0]) return false;
  strncpy(name, nameOf(lostNewsId), CORE_NAME_LEN);
  name[CORE_NAME_LEN] = 0;
  *found = lostNewsFound;
  lostNewsId[0] = 0;
  return true;
}

bool core_demo_group() { return demoGroup; }
void core_group_id_hex(char out[9]) { toHex(groupId, GID_LEN, out); }
const char *core_group_label() { return groupLabel; }
const char *core_group_pin() { return groupPin; }

// Group ID and key from the name and PIN: SHA-256 of both, first 4 bytes the ID, next 16 the key.
// The name is not case sensitive, so "Festival" and "festival" are the same group.
static void groupFromWords(const char *name, const char *pin, uint8_t out[GID_LEN + 16]) {
  String text = "STKickstarter group\n";
  for (const char *c = name; *c; c++) text += (char)toupper((unsigned char)*c);
  text += "\n";
  text += pin;
  uint8_t hash[32];
  mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const uint8_t *)text.c_str(), text.length(), hash);
  memcpy(out, hash, GID_LEN + 16);
  if (memcmp(out, DEMO_GID, GID_LEN) == 0) out[0] ^= 0x80;  // never collide with the demo group's ID
}

void core_group_join(const char *name, const char *pin) {
  uint8_t group[GID_LEN + 16];
  groupFromWords(name, pin, group);
  setGroup(group, false);  // skip redundant glabel/gpin NVS erase before writing new values below
  strncpy(groupLabel, name, sizeof(groupLabel) - 1);
  groupLabel[sizeof(groupLabel) - 1] = 0;
  strncpy(groupPin, pin, sizeof(groupPin) - 1);
  groupPin[sizeof(groupPin) - 1] = 0;
  prefs.putString("glabel", groupLabel);
  prefs.putString("gpin", groupPin);
  drawScreen();
}

void core_group_create(const char *name, char pin_out[CORE_PIN_LEN + 1]) {
  static const char LETTERS[] = "ABCDEFGHJKLMNPQRSTUVWXYZ";  // no I and O: they look like 1 and 0
  for (int i = 0; i < CORE_PIN_LEN; i++) pin_out[i] = i == 3 ? '-' : LETTERS[esp_random() % (sizeof(LETTERS) - 1)];
  pin_out[CORE_PIN_LEN] = 0;
  core_group_join(name, pin_out);
}

void core_group_leave() { setGroup(nullptr); }

static const Friend *friendAt(int i) {
  for (auto &f : members.friends)
    if (f.id[0] && i-- == 0) return &f;
  return nullptr;
}

int core_friend_count() {
  int n = 0;
  while (friendAt(n)) n++;
  return n;
}

const char *core_friend_name(int i) { return friendAt(i) ? friendAt(i)->name : ""; }
const char *core_friend_id(int i) { return friendAt(i) ? friendAt(i)->id : ""; }

uint32_t core_friend_color(const char *id) {
  const Friend *f = members.find(id);
  return f ? f->color : 0;
}

bool core_friend_lost(const char *id) {
  const Friend *f = members.find(id);
  return f && f->lost;
}

const char *core_name_of(const char *id) { return nameOf(id); }

int core_peers(CorePeer *out, int max) {
  if (lostMode) return 0;   // a finder sees nobody
  double lat, lon;
  int own = ownPos(lat, lon);
  int n = 0;
  for (auto &p : peers) {
    if (!p.used || n >= max) continue;
    CorePeer &c = out[n++];
    memset(&c, 0, sizeof(c));
    strncpy(c.id, p.id, sizeof(c.id) - 1);
    strncpy(c.name, nameOf(p.id), sizeof(c.name) - 1);
    c.has_distance = own != 0;
    if (own) {
      c.distance_m = TinyGPSPlus::distanceBetween(lat, lon, p.lat, p.lon);
      c.bearing_deg = TinyGPSPlus::courseTo(lat, lon, p.lat, p.lon);
    }
    c.age_s = p.restored ? -1 : (long)((millis() - p.at) / 1000);
    c.rssi = p.rssi;
    c.snr = p.snr;
  }
  // newest first; restored ones (unknown age) last
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0; j--) {
      long a = out[j - 1].age_s < 0 ? LONG_MAX : out[j - 1].age_s;
      long b = out[j].age_s < 0 ? LONG_MAX : out[j].age_s;
      if (b >= a) break;
      CorePeer t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
    }
  return n;
}

void core_gps(CoreGps *out) {
  double lat, lon;
  out->fix = ownPos(lat, lon);
  out->sats = gps.satellites.isValid() ? gps.satellites.value() : 0;
  out->walking = out->fix == 1 && gps.speed.isValid() && gps.speed.age() < 5000 && gps.speed.kmph() > WALKING_KMH &&
                 gps.course.isValid();
  out->course_deg = out->walking ? gps.course.deg() : 0;
  out->hdop = gps.hdop.isValid() ? gps.hdop.hdop() : 0;
}

void core_find_me() { sendFindMe(); }

bool core_flashing(char from_name[CORE_NAME_LEN + 1]) {
  if ((int32_t)(millis() - flashUntil) >= 0) return false;
  if (from_name) {
    strncpy(from_name, nameOf(flashFrom), CORE_NAME_LEN);
    from_name[CORE_NAME_LEN] = 0;
  }
  return true;
}

int core_preset_count() { return numPresets; }
const char *core_preset(int i) { return i >= 0 && i < numPresets ? presets[i] : ""; }

static void savePresets() {
  if (!numPresets) {
    defaultPresets();
    prefs.remove("presets");
  } else {
    prefs.putBytes("presets", presets, sizeof(presets));
  }
  printNames();
  drawScreen();
}

void core_preset_set(int i, const char *text) {
  if (i < 0 || i > numPresets || i >= MAX_PRESETS) return;
  char clean[PRESET_LEN + 1] = "";
  size_t n = 0;
  for (const char *c = text; *c && n < PRESET_LEN; c++)
    if (*c >= 0x20 && *c < 0x7f) clean[n++] = *c;
  if (!n) return;
  memset(presets[i], 0, sizeof(presets[i]));
  memcpy(presets[i], clean, n);
  if (i == numPresets) numPresets++;
  savePresets();
}

void core_preset_delete(int i) {
  if (i < 0 || i >= numPresets) return;
  for (int k = i; k < numPresets - 1; k++) memcpy(presets[k], presets[k + 1], sizeof(presets[k]));
  memset(presets[--numPresets], 0, sizeof(presets[0]));
  savePresets();  // an empty list goes back to the defaults, as with the app
}

bool core_send(const char *text) { return sendOwn(text); }
SendState core_send_state() { return sendState; }
const char *core_send_text() { return sendText; }
const char *core_last_from() { return lastFrom[0] == '-' ? "" : nameOf(lastFrom); }
const char *core_last_text() { return lastText.c_str(); }
uint32_t core_received_count() { return recvCount; }

bool core_take_sent_elsewhere() {
  bool r = sentElsewhere;
  sentElsewhere = false;
  return r;
}

bool core_take_incoming() {
  bool r = incoming;
  incoming = false;
  return r;
}

bool core_setup_open() { return setupOpen; }
uint32_t core_setup_code() { return setupCode; }
uint32_t core_setup_seconds_left() {
  if (!setupOpen) return 0;
  int32_t left = (int32_t)(setupUntil - millis());
  return left > 0 ? (left + 999) / 1000 : 0;
}
bool core_setup_client() { return setupOpen && bleServer && bleServer->getConnectedCount() > 0; }
void core_setup_start() { openSetup(); }
void core_setup_stop() { closeSetup(); }

bool core_take_setup_done() {
  bool r = setupDone;
  setupDone = false;
  return r;
}

void core_radio_stats(uint32_t *tx_count, uint32_t *tx_fail, uint32_t *tx_timeout,
                      uint32_t *last_toa_ms, uint32_t *max_toa_ms, uint8_t *tx_q_hwm) {
  if (tx_count) *tx_count = radioTxCount.load(std::memory_order_relaxed);
  if (tx_fail) *tx_fail = radioTxFail.load(std::memory_order_relaxed);
  if (tx_timeout) *tx_timeout = radioTxTimeout.load(std::memory_order_relaxed);
  if (last_toa_ms) *last_toa_ms = radioLastToaMs.load(std::memory_order_relaxed);
  if (max_toa_ms) *max_toa_ms = radioMaxToaMs.load(std::memory_order_relaxed);
  if (tx_q_hwm) *tx_q_hwm = radioTxQHwm.load(std::memory_order_relaxed);
}

// ============================================================================
// Power hooks for hal/power.cpp
// ============================================================================

// The board only uses Bluetooth while the setup window is open, so NimBLE starts long after boot. Arduino frees
// the controller's memory at boot unless a library claims it; this keeps it, as when NimBLE started in setup().
extern "C" bool btInUse() { return true; }

void core_power_info(CorePowerInfo *out) {
  memset(out, 0, sizeof(*out));
  out->ble_on = bleUp;
  out->gnss_on = gnssRunning;
  out->gnss_reset = gnssInReset;
  out->gnss_phase = gnssPhase;
  out->accel = accelAddr != 0;
  out->moving = isMoving();
  out->still_fix = fixAt && (int32_t)(millis() - fixAt) >= KEEP_FIX_MS && stillFixOk(millis());
  out->pos_interval_ms = posInterval();
  out->ttff_last_ms = gnssTtffMs;
  out->gnss_on_ms = gnssOnTotalMs + (gnssRunning ? millis() - gnssOnAt : 0);
  out->radio_tx_ms = radioToaTotalMs.load(std::memory_order_relaxed);
  out->radio_rx_count = radioRxCount.load(std::memory_order_relaxed);
}

// Next core deadline: lowers *ms to the time until t (false when it is due now).
static bool clipTo(uint32_t *ms, uint32_t t, uint32_t now) {
  const int32_t left = (int32_t)(t - now);
  if (left <= 5) return false;
  if ((uint32_t)left < *ms) *ms = (uint32_t)left;
  return true;
}

bool core_light_sleep_begin(uint32_t *max_ms) {
  const uint32_t now = millis();
  if (setupOpen || bleUp || Serial.available()) return false;
  if ((int32_t)(now - flashUntil) < 0) return false;                        // LED is blinking
  for (auto &a : pendingAcks)
    if (a.active) return false;                                             // due within 30 ms
  if (radioOk) {
    if (!radioLock || radioTxBusy) return false;
    if (uxQueueMessagesWaiting(radioTxQ) || uxQueueMessagesWaiting(radioRxQ)) return false;
  }
  for (auto &p : outbox)
    if (p.active && !clipTo(max_ms, p.nextAt, now)) return false;          // retry/first send due
  double la, lo;
  if (ownPos(la, lo) && !clipTo(max_ms, nextPosAt, now)) return false;    // position due
  if (!demoGroup) {
    if (!clipTo(max_ms, nextNameAt, now)) return false;                     // name, lock request or answer due
    for (uint32_t at : lockAt)
      if (at && !clipTo(max_ms, at, now)) return false;
    if (voidAt && !clipTo(max_ms, voidAt, now)) return false;
  }
  if (gnssPhase == GNSS_OFF && power_gps_policy() == GpsPolicy::DUTY && !clipTo(max_ms, gnssOffUntil, now))
    return false;                                                           // GNSS search due
  if ((peersDirty || sendersDirty) && !clipTo(max_ms, savedAt + SAVE_EVERY_MS, now)) return false;
  if (!radioOk) return true;
  // Lock last: from here the radio task cannot start an SPI transfer until core_light_sleep_end().
  if (xSemaphoreTake(radioLock, 0) != pdTRUE) return false;
  if (radioTxBusy || digitalRead(LORA_DIO1) == HIGH) {   // an IRQ is pending: let the task handle it first
    xSemaphoreGive(radioLock);
    return false;
  }
  // Level wake on DIO1, with its edge interrupt off meanwhile: a level-type interrupt left enabled would fire
  // nonstop after the wake (gpio_wakeup_enable() changes the pin's interrupt type).
  gpio_intr_disable((gpio_num_t)LORA_DIO1);
  gpio_wakeup_enable((gpio_num_t)LORA_DIO1, GPIO_INTR_HIGH_LEVEL);
  return true;
}

void core_light_sleep_end() {
  if (!radioOk) return;
  gpio_wakeup_disable((gpio_num_t)LORA_DIO1);
  gpio_set_intr_type((gpio_num_t)LORA_DIO1, GPIO_INTR_POSEDGE);   // RadioLib's setDio1Action(): RISING
  gpio_intr_enable((gpio_num_t)LORA_DIO1);
  xSemaphoreGive(radioLock);
  // A packet that ended during the sleep raised DIO1 without an edge interrupt: hand it over now.
  if (digitalRead(LORA_DIO1) == HIGH && radioTaskHandle) xTaskNotify(radioTaskHandle, RADIO_NOTIFY_DIO1, eSetBits);
}

void core_vext_changed(bool on) {
  if (!on) {
    gnssHalt(true);
    return;
  }
  if (power_gps_policy() == GpsPolicy::OFF) gnssHalt(false);   // powered for the built-in screen; GNSS in reset
  else gnssRun();
}

void core_prepare_shutdown() {
  if (setupOpen) closeSetup();
  deinitBle();
  if (radioOk && radioLock && xSemaphoreTake(radioLock, pdMS_TO_TICKS(500)) == pdTRUE) {
    radio.sleep();   // ~1 uA; the lock is never given back, so the radio task stays off the SPI bus
  }
  gnssHalt(true);
  if (accelAddr) accelWrite(0x2D, 0x00);   // ADXL345 standby (0.1 uA)
  digitalWrite(LED_PIN, LOW);
  if (peersDirty || sendersDirty) saveState();
}

#endif  // BOARD_HELTEC_TRACKER
