// LoRa chat and friend finder between Heltec Wireless Tracker V1.1/V1.2 boards.
// The Mac app (firmware/chat) talks to the board over USB serial; the board relays over LoRa.
// Each board shares its GNSS position; the screen shows distance and an arrow to the other board.
// Pins from Meshtastic variants/esp32s3/heltec_wireless_tracker/variant.h.
//
// Serial, host to board:  INFO | SEND <n> <text> | READ <from> <n> | GROUP <id hex8> <key hex32> | GROUP demo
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
//                         P <from> <lat> <lon> | F <from>
// Each radio packet travels encrypted for one group: [group ID 4][nonce 12][AES-128-GCM ciphertext][tag 16].
// The plaintext starts with the sender's 4-byte frame counter, so a recorded packet can't be replayed.
#include <Arduino.h>
#include <Preferences.h>
#include <mbedtls/gcm.h>
#include <SPI.h>
#include <RadioLib.h>
#include <Adafruit_ST7735.h>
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

// ST7735S 80x160 TFT, powered from the Vext rail
#define TFT_CS 38
#define TFT_RST 39
#define TFT_DC 40
#define TFT_SCLK 41
#define TFT_MOSI 42
#define TFT_BL 21
#define VEXT_EN 3  // active HIGH on V1.1/V1.2, also powers the GNSS

// UC6580 GNSS on UART1, LED and USER button
#define GNSS_RX 33
#define GNSS_TX 34
#define GNSS_RST 35  // active LOW
#define LED_PIN 18
#define BUTTON_PIN 0  // USER button, LOW when pressed

// EU868 g3 sub-band (869.4-869.65 MHz, 10% duty cycle). Boards sit on a desk, so low power.
#define FREQ_MHZ 869.525
#define BW_KHZ 125.0
#define SF 7
#define CR 5
#define SYNC_WORD RADIOLIB_SX126X_SYNC_WORD_PRIVATE
#define TX_DBM 2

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
#define FLASH_MS 10000
#define LONG_PRESS_MS 800
#define MAX_PEERS 8
#define PRESET_N0 100000     // presets sent from the board count from here; the Mac app uses 1-65535
#define SETUP_PRESS_MS 3000  // holding the button this long opens the setup window
#define SETUP_OPEN_MS 120000
#define SETUP_TRIES 3        // wrong codes before the window closes
#define NAME_LEN 12
#define MAX_FRIENDS 8

#define GID_LEN 4
#define NONCE_LEN 12
#define TAG_LEN 16
#define OVERHEAD (GID_LEN + NONCE_LEN + TAG_LEN)  // 32 bytes on every radio packet
#define CTR_LEN 4
#define CTR_BLOCK 256         // counters reserved in flash per write
#define MAX_SENDERS 16
#define SAVE_EVERY_MS 60000   // flash wears out after ~100k erases, so changes wait up to a minute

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
SPIClass tftSpi(HSPI);
SX1262 radio = new Module(LORA_CS, LORA_DIO1, LORA_RST, LORA_BUSY, loraSpi, SPISettings(8000000, MSBFIRST, SPI_MODE0));
Adafruit_ST7735 tft(&tftSpi, TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16 canvas(160, 80);  // off-screen framebuffer: 1 burst SPI transfer, zero flicker, dirty-checked
uint32_t lastFrameHash = 0;
bool frameDrawn = false;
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

// Names the user gave over Bluetooth: the board's own and its friends', by board ID.
struct Friend {
  char id[5];
  char name[NAME_LEN + 1];
};
Friend friends[MAX_FRIENDS];
char myName[NAME_LEN + 1] = "";

// The friend's name for a board ID, or the ID itself
const char *nameOf(const char *id) {
  for (auto &f : friends)
    if (f.id[0] && strcmp(f.id, id) == 0) return f.name;
  return id;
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
enum Screen { LOCATE, CHAT, PRESET } screen = LOCATE;
int preset = 0;                // which preset the PRESET screen shows
unsigned presetCount = 0;      // presets sent, for numbering
unsigned presetN = 0;          // number of the last preset sent
int presetSent = -1;           // which preset that was
const char *presetState = "";  // what happened to it, shown on that preset's screen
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
float lastRssi = 0, lastSnr = 0;
String lastText = "";
char lastFrom[5] = "-";
String serialLine;
volatile bool rxFlag = false;

void IRAM_ATTR onDio1() { rxFlag = true; }

// Own position: 2 = test position, 1 = GNSS fix, 0 = unknown
int ownPos(double &lat, double &lon) {
  if (simPos) {
    lat = simLat;
    lon = simLon;
    return 2;
  }
  if (gps.location.isValid() && gps.location.age() < 5000) {
    lat = gps.location.lat();
    lon = gps.location.lng();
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

void drawArrow(int cx, int cy, double deg, uint16_t color) {
  // ESP32-S3 hardware float FPU: compute sinf/cosf once and derive wings via angle-addition (cos/sin of 2.5 rad).
  static constexpr float COS_WING = -0.8011436f;  // cos(2.5)
  static constexpr float SIN_WING =  0.5984721f;  // sin(2.5)
  const float a = (float)deg * 0.0174532925f;
  const float sa = sinf(a), ca = cosf(a);
  const int tipX = cx + (int)(30.0f * sa), tipY = cy - (int)(30.0f * ca);
  const int tailX = cx - (int)(8.0f * sa), tailY = cy + (int)(8.0f * ca);
  // sin(a +- 2.5) = sa*cos(2.5) +- ca*sin(2.5); cos(a +- 2.5) = ca*cos(2.5) -+ sa*sin(2.5)
  const float sP = sa * COS_WING + ca * SIN_WING, cP = ca * COS_WING - sa * SIN_WING;
  const float sM = sa * COS_WING - ca * SIN_WING, cM = ca * COS_WING + sa * SIN_WING;
  canvas.fillTriangle(tipX, tipY, cx + (int)(20.0f * sP), cy - (int)(20.0f * cP), tailX, tailY, color);
  canvas.fillTriangle(tipX, tipY, cx + (int)(20.0f * sM), cy - (int)(20.0f * cM), tailX, tailY, color);
}

void drawLocate() {
  canvas.fillScreen(ST77XX_BLACK);
  canvas.drawCircle(40, 40, 36, ST77XX_WHITE);
  double lat, lon;
  int own = ownPos(lat, lon);
  Peer *p = latestPeer();
  canvas.setTextSize(1);
  canvas.setTextColor(ST77XX_WHITE);
  canvas.setCursor(84, 0);
  if (!p) {
    canvas.print("Geen vriend");
    canvas.setCursor(84, 12);
    canvas.print("in de buurt");
  } else {
    uint32_t age = (millis() - p->at) / 1000;
    bool stale = p->restored || age > PEER_STALE_S;
    canvas.setTextColor(stale ? ST77XX_RED : ST77XX_YELLOW);
    if (nameOf(p->id) == p->id) canvas.printf("Vriend %s", p->id);
    else canvas.print(nameOf(p->id));
    if (own) {
      double dist = TinyGPSPlus::distanceBetween(lat, lon, p->lat, p->lon);
      double bearing = TinyGPSPlus::courseTo(lat, lon, p->lat, p->lon);
      canvas.setTextColor(ST77XX_WHITE);
      canvas.setTextSize(2);
      canvas.setCursor(84, 12);
      if (dist < 1000) canvas.printf("%.0f m", dist);
      else canvas.printf("%.1fkm", dist / 1000);
      canvas.setTextSize(1);
      canvas.setCursor(84, 32);
      canvas.printf("%.0f %s", bearing, compassPoint(bearing));
      bool walking = own == 1 && gps.speed.isValid() && gps.speed.kmph() > WALKING_KMH && gps.course.isValid();
      if (dist < NEARBY_M) {
        canvas.setCursor(16, 36);
        canvas.print("Dichtbij");
      } else if (walking) {
        drawArrow(40, 40, bearing - gps.course.deg(), ST77XX_GREEN);  // screen top = walking direction
        canvas.setCursor(2, 0);
        canvas.print("loop");
      } else {
        drawArrow(40, 40, bearing, ST77XX_CYAN);  // map direction: hold the screen top to the north
        canvas.setCursor(37, 6);
        canvas.print("N");
      }
    } else {
      canvas.setCursor(84, 16);
      canvas.setTextColor(ST77XX_WHITE);
      canvas.print("Wacht op");
      canvas.setCursor(84, 26);
      canvas.print("eigen GPS");
    }
    if (p->restored) {
      canvas.setTextColor(ST77XX_RED);
      canvas.setCursor(82, 46);  // 13 characters only fit from x 82
      canvas.print("voor herstart");
    } else {
      canvas.setTextColor(ST77XX_WHITE);
      canvas.setCursor(84, 46);
      canvas.printf("%lus geleden", age);
    }
  }
  if (!p || !own) {
    canvas.setTextSize(3);
    canvas.setCursor(32, 30);
    canvas.print("?");
    canvas.setTextSize(1);
  }
  if (demoGroup) {  // the demo group's key is public, so no real position goes out
    canvas.setTextColor(ST77XX_MAGENTA);
    canvas.setCursor(82, 58);
    canvas.print("Stel groep in");
  }
  canvas.setCursor(84, 70);
  canvas.setTextColor(own ? ST77XX_GREEN : ST77XX_RED);
  if (own == 2) canvas.print("GPS test");
  else canvas.printf("GPS %s %lu", own ? "sat" : "zoekt", gps.satellites.isValid() ? gps.satellites.value() : 0);
}

void presentCanvas() {
  const uint32_t *words = reinterpret_cast<const uint32_t *>(canvas.getBuffer());
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < (160 * 80) / 2; i++) {
    h ^= words[i];
    h *= 16777619u;
  }
  if (frameDrawn && h == lastFrameHash) return;  // identical frame: skip SPI transfer completely
  lastFrameHash = h;
  frameDrawn = true;
  tft.drawRGBBitmap(0, 0, canvas.getBuffer(), 160, 80);
}

void drawFlash() {
  bool on = (millis() / 400) % 2;
  canvas.fillScreen(on ? ST77XX_YELLOW : ST77XX_BLACK);
  canvas.setTextColor(on ? ST77XX_BLACK : ST77XX_YELLOW);
  canvas.setTextSize(2);
  canvas.setCursor(8, 20);
  canvas.printf("%s zoekt", flashFrom);
  canvas.setCursor(8, 44);
  canvas.print("je!");
  canvas.setTextSize(1);
  presentCanvas();
}

void drawPreset() {
  canvas.fillScreen(ST77XX_BLACK);
  canvas.setTextSize(1);
  canvas.setTextColor(ST77XX_YELLOW);
  canvas.setCursor(0, 0);
  canvas.printf("Bericht %d/%d", preset + 1, numPresets);
  canvas.setTextColor(ST77XX_WHITE);
  canvas.setTextSize(2);
  // 13 characters fit on a line: break a longer preset at its last space before that, or else at 13.
  const char *text = presets[preset];
  int len = strlen(text), cut = len;
  if (len > 13) {
    cut = 13;
    for (int i = 13; i > 0; i--)
      if (text[i] == ' ') {
        cut = i;
        break;
      }
  }
  canvas.setCursor(0, len > 13 ? 14 : 22);
  canvas.printf("%.*s", cut, text);
  if (len > 13) {
    canvas.setCursor(0, 32);
    canvas.print(text + cut + (text[cut] == ' '));
  }
  canvas.setTextSize(1);
  canvas.setTextColor(ST77XX_GREEN);
  canvas.setCursor(0, 50);
  if (preset == presetSent) canvas.print(presetState);
  canvas.setTextColor(ST77XX_CYAN);
  canvas.setCursor(0, 70);
  canvas.print("kort: verder  lang: stuur");
}

void drawSetup() {
  canvas.fillScreen(ST77XX_BLACK);
  canvas.setTextSize(1);
  canvas.setTextColor(ST77XX_YELLOW);
  canvas.setCursor(0, 0);
  canvas.print("Instellen via Bluetooth");
  canvas.setTextColor(ST77XX_WHITE);
  canvas.setCursor(0, 14);
  canvas.print(bleName);
  canvas.setTextSize(3);
  canvas.setCursor(0, 30);
  canvas.printf("%06lu", (unsigned long)setupCode);
  canvas.setTextSize(1);
  canvas.setTextColor(ST77XX_CYAN);
  canvas.setCursor(0, 64);
  canvas.printf("Nog %lus open", (unsigned long)(setupUntil - millis()) / 1000);
}

void showStats();
void drawScreen() {
  if ((int32_t)(millis() - flashUntil) < 0) {
    drawFlash();
    return;
  }
  if (setupOpen) drawSetup();
  else if (screen == LOCATE) drawLocate();
  else if (screen == PRESET) drawPreset();
  else showStats();
  presentCanvas();
}

// Queue a message from the board itself; the Mac app hears about it through PRESET.
void sendPreset() {
  const char *text = presets[preset];
  for (auto &p : outbox) {
    if (!p.active) {
      presetN = PRESET_N0 + presetCount++ % 100000;
      presetSent = preset;
      p = {true, presetN, 0, millis(), text};
      presetState = "Versturen...";
      Serial.printf("PRESET %u %s\n", presetN, text);
      return;
    }
  }
  presetSent = preset;
  presetState = "Wachtrij vol";
}

void showStats() {
  canvas.fillScreen(ST77XX_BLACK);
  canvas.setTextSize(1);
  canvas.setCursor(0, 0);
  canvas.setTextColor(ST77XX_YELLOW);
  if (myName[0]) canvas.printf("%s  ID %s\n", myName, myId);
  else canvas.printf("ID %s\n", myId);
  if (demoGroup) canvas.print("Groep demo, stel groep in\n");
  else canvas.printf("Groep %02X%02X%02X%02X\n", groupId[0], groupId[1], groupId[2], groupId[3]);
  canvas.setTextColor(ST77XX_WHITE);
  canvas.printf("Verzonden %lu  Ontv. %lu\n", sentCount, recvCount);
  canvas.printf("RSSI %.0f  SNR %.1f\n", lastRssi, lastSnr);
  canvas.setTextColor(ST77XX_CYAN);
  canvas.printf("Van %s:\n", nameOf(lastFrom));
  canvas.setTextColor(ST77XX_WHITE);
  canvas.print(lastText.substring(0, 26 * 5));
}

void sendFrame(const uint8_t *frame, size_t len) {
  int state = radio.transmit(frame, len);
  if (state != RADIOLIB_ERR_NONE) Serial.printf("ERR radio tx %d\n", state);
  rxFlag = false;
  radio.startReceive();
}

// Non-blocking ACK queue: preserves 30 ms radio turnaround without stalling loop() / GNSS / button.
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

void handleRadio(const char *pkt, size_t pktLen) {
  if (!pktLen) return;
  float rssi = radio.getRSSI(), snr = radio.getSNR();
  char kind = pkt[0];
  char a[5] = "", b[5] = "";
  unsigned n = 0;
  int textAt = 0;

  if (kind == 'M' && sscanf(pkt, "M %4s %u %n", a, &n, &textAt) == 2 && textAt > 0) {
    if (strcmp(a, myId) == 0) return;
    queueAck(a, n);  // non-blocking 30 ms turnaround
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
    screen = CHAT;
    drawScreen();
  } else if (kind == 'A' && sscanf(pkt, "A %4s %4s %u", a, b, &n) == 3 && strcmp(b, myId) == 0) {
    for (auto &p : outbox) {
      if (p.active && p.n == n) {
        p.active = false;
        lastRssi = rssi;
        lastSnr = snr;
        Serial.printf("DELIVERED %u %.0f %.1f\n", n, rssi, snr);
        if (n == presetN) presetState = "Afgeleverd";
        drawScreen();
      }
    }
  } else if (kind == 'R' && sscanf(pkt, "R %4s %4s %u", a, b, &n) == 3 && strcmp(b, myId) == 0) {
    Serial.printf("READ %s %u\n", a, n);
  } else if (kind == 'P' && sscanf(pkt, "P %4s %n", a, &textAt) == 1 && textAt > 0 && strcmp(a, myId) != 0) {
    char *end;
    double plat = strtod(pkt + textAt, &end), plon = strtod(end, nullptr);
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
    nextReportAt = 0;  // report the new position right away
  } else if (kind == 'F' && sscanf(pkt, "F %4s", a) == 1 && strcmp(a, myId) != 0) {
    strcpy(flashFrom, a);
    flashUntil = millis() + FLASH_MS;
    Serial.printf("FINDME %s\n", a);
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
  float rssi = radio.getRSSI();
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
  if (p.n == presetN) presetState = "Niet afgeleverd";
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
void setGroup(const uint8_t *group) {
  saveState();  // the old group's replay table, before it is swapped out
  if (!group || (memcmp(group, DEMO_GID, GID_LEN) == 0 && memcmp(group + GID_LEN, DEMO_KEY, 16) == 0)) {
    prefs.remove("group");
    useGroup(DEMO_GID, DEMO_KEY, true);
  } else {
    prefs.putBytes("group", group, GID_LEN + 16);
    useGroup(group, group + GID_LEN, false);
  }
  forgetState();
  printGroup();
  drawScreen();
}

void printNames() {
  if (myName[0]) Serial.printf("NAME %s\n", myName);
  for (auto &f : friends)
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
#define GATT_VERSION 2  // raise when characteristics are added or removed

enum {
  EV_UNLOCKED = 1, EV_WRONG = 2, EV_LOCKED = 4, EV_BAD = 8, EV_GROUP = 16, EV_NAME = 32, EV_FRIENDS = 64,
  EV_CLOSE = 128, EV_PRESETS = 256
};
portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;  // guards bleEvents, newGroup and newPresets between the two tasks
uint16_t bleEvents = 0;
uint8_t newGroup[GID_LEN + 16];
char newPresets[MAX_PRESETS][PRESET_LEN + 1];
int newPresetCount = 0;
// Only the connection that wrote the right code may write, so a second client that connected earlier gets nothing.
volatile uint16_t unlockedConn = BLE_HS_CONN_HANDLE_NONE;
volatile bool wrote = false;
uint8_t wrongTries = 0;
NimBLEServer *bleServer;
NimBLECharacteristic *unlockChr, *groupChr, *nameChr, *friendsChr, *presetsChr;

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
    nameChr->setValue("");
    friendsChr->setValue("");
    presetsChr->setValue("");
    if (wrote && writer) bleEvent(EV_CLOSE);
  }

  // Name and friends are only written in this task, so reading them here needs no lock. Like writes, they wait for
  // the code: before that a read returns nothing.
  void onRead(NimBLECharacteristic *c, NimBLEConnInfo &info) override {
    bool mine = info.getConnHandle() == unlockedConn;
    if (c == unlockChr) {
      c->setValue((uint8_t)mine);
    } else if (!mine) {
      c->setValue("");
    } else if (c == nameChr) {
      c->setValue(myName);
    } else if (c == friendsChr) {
      String text;
      for (auto &f : friends)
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
    Friend parsed[MAX_FRIENDS];
    char parsedPresets[MAX_PRESETS][PRESET_LEN + 1];
    int presetCount;
    if (c == groupChr && n == GID_LEN + 16) {
      taskENTER_CRITICAL(&bleMux);
      memcpy(newGroup, d, n);
      bleEvents |= EV_GROUP;
      taskEXIT_CRITICAL(&bleMux);
    } else if (c == nameChr && n <= NAME_LEN && printable(d, n)) {
      memset(myName, 0, sizeof(myName));
      memcpy(myName, d, n);
      bleEvent(EV_NAME);
    } else if (c == friendsChr && parseFriends(d, n, parsed)) {
      memcpy(friends, parsed, sizeof(friends));
      bleEvent(EV_FRIENDS);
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

void initBle() {
  snprintf(bleName, sizeof(bleName), "Buddy-%s", myId);
  NimBLEDevice::init(bleName);
  NimBLEDevice::setMTU(256);  // fit friends & presets in a single ATT write instead of 20-byte chunks
  NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, no MITM protection (Just Works), Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  bleServer = NimBLEDevice::createServer();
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
  for (auto c : {unlockChr, groupChr, nameChr, friendsChr, presetsChr}) c->setCallbacks(&setupCallbacks);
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
}

// Opens the window, or keeps it open for another 2 minutes. Advertising starts in serviceSetup().
void openSetup() {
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
  Serial.printf("SETUP open\n");
  drawScreen();
}

void closeSetup() {
  if (!setupOpen) return;
  setupOpen = false;
  unlockedConn = BLE_HS_CONN_HANDLE_NONE;
  NimBLEDevice::stopAdvertising();
  for (uint16_t h : bleServer->getPeerDevices()) bleServer->disconnect(h);
  Serial.printf("SETUP closed\n");
  drawScreen();
}

void serviceSetup() {
  if (!setupOpen) return;
  uint16_t ev;
  uint8_t group[GID_LEN + 16];
  taskENTER_CRITICAL(&bleMux);
  ev = bleEvents;
  bleEvents = 0;
  memcpy(group, newGroup, sizeof(group));
  if (ev & EV_PRESETS) {
    memcpy(presets, newPresets, sizeof(presets));
    numPresets = newPresetCount;
  }
  taskEXIT_CRITICAL(&bleMux);
  if (ev & EV_UNLOCKED) Serial.printf("SETUP unlocked\n");
  if (ev & EV_WRONG) Serial.printf("SETUP wrong code\n");
  if (ev & EV_LOCKED) Serial.printf("SETUP locked\n");
  if (ev & EV_BAD) Serial.printf("SETUP bad value\n");
  if (ev & EV_GROUP) setGroup(group);
  // A write during the save sets the event again, so the next pass saves the newer value.
  if (ev & EV_NAME) prefs.putString("name", myName);
  if (ev & EV_FRIENDS) prefs.putBytes("friends", friends, sizeof(friends));
  if (ev & EV_PRESETS) {
    if (!numPresets) {
      defaultPresets();
      prefs.remove("presets");
    } else {
      prefs.putBytes("presets", presets, sizeof(presets));
    }
    if (preset >= numPresets) preset = 0;
    presetSent = -1;  // its delivery state belongs to the old list
  }
  if (ev & (EV_NAME | EV_FRIENDS | EV_PRESETS)) {
    printNames();
    drawScreen();
  }
  if ((ev & EV_CLOSE) || (int32_t)(millis() - setupUntil) >= 0) closeSetup();
  else if (!bleServer->getConnectedCount() && !NimBLEDevice::getAdvertising()->isAdvertising())
    NimBLEDevice::startAdvertising();
}

void sendFindMe() {
  char pkt[16];
  int k = snprintf(pkt, sizeof(pkt), "F %s", myId);
  if (k > 0) transmit(pkt, (size_t)k);
  Serial.printf("FINDSENT\n");
}

uint8_t accelAddr = 0;  // 0 when no ADXL345 answered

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
      accelWrite(0x2C, 0x0A);                           // BW_RATE: 100 Hz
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
  if (line == "INFO") {
    Serial.printf("ID %s\n", myId);
    printGroup();
    printNames();
    printLast();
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
  } else if (line.length()) {
    Serial.printf("ERR unknown command\n");
  }
}

void setup() {
  Serial.begin(115200);
  // Wait briefly for USB CDC without stalling 1.5 s on every boot.
  uint32_t serialWait = millis();
  while (!Serial && millis() - serialWait < 200) delay(5);

  pinMode(VEXT_EN, OUTPUT);
  digitalWrite(VEXT_EN, HIGH);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  delay(20);
  tftSpi.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(INITR_MINI160x80_PLUGIN);
  tft.setSPISpeed(27000000);  // 27 MHz SPI instead of default slow clock
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);
  frameDrawn = false;

  uint64_t mac = ESP.getEfuseMac();
  snprintf(myId, sizeof(myId), "%02X%02X", (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));

  loraSpi.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);
  int state = radio.begin(FREQ_MHZ, BW_KHZ, SF, CR, SYNC_WORD, TX_DBM, 8, 1.8);
  if (state == RADIOLIB_ERR_NONE) state = radio.setDio2AsRfSwitch(true);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("ERR radio init %d\n", state);
    tft.setTextColor(ST77XX_RED);
    tft.printf("Radio fout %d", state);
    while (true) delay(1000);
  }
  Serial.printf("# radio %.3f MHz SF%d BW%.0f %d dBm\n", FREQ_MHZ, SF, BW_KHZ, TX_DBM);

  pinMode(GNSS_RST, OUTPUT);
  digitalWrite(GNSS_RST, HIGH);
  gnssSerial.setRxBufferSize(1024);
  gnssSerial.begin(115200, SERIAL_8N1, GNSS_RX, GNSS_TX);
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
  printGroup();
  restoreState();
  prefs.getString("name", myName, sizeof(myName));
  if (prefs.getBytesLength("friends") == sizeof(friends)) prefs.getBytes("friends", friends, sizeof(friends));
  defaultPresets();
  if (prefs.getBytesLength("presets") == sizeof(presets)) {
    prefs.getBytes("presets", presets, sizeof(presets));
    numPresets = 0;
    while (numPresets < MAX_PRESETS && presets[numPresets][0]) numPresets++;
    if (!numPresets) defaultPresets();
  }
  printNames();
  printLast();
  txCtr = txCtrEnd = prefs.getUInt("ctr", 0);  // the first transmit reserves the next block

  radio.setDio1Action(onDio1);
  radio.startReceive();
  randomSeed(esp_random());
  initBle();
  drawScreen();
}

void serviceOutbox();

void serviceLocation() {
  int avail = gnssSerial.available();
  if (avail > 0) {
    uint8_t buf[128];
    while (avail > 0) {
      int n = gnssSerial.read(buf, avail > (int)sizeof(buf) ? (int)sizeof(buf) : avail);
      if (n <= 0) break;
      for (int i = 0; i < n; i++) gps.encode((char)buf[i]);
      avail -= n;
    }
  }

  // USER button. Short press: next screen, through locate, chat and each preset message.
  // Long press: send the preset on screen, or elsewhere ask the other board to flash.
  // Holding it 3 seconds opens the setup window instead.
  static bool setupHeld = false;
  bool down = digitalRead(BUTTON_PIN) == LOW;
  if (down && !buttonDownAt) buttonDownAt = millis() | 1;
  if (down && !setupHeld && millis() - buttonDownAt >= SETUP_PRESS_MS) {
    setupHeld = true;
    openSetup();
  }
  if (!down && buttonDownAt) {
    if (setupHeld) {
      setupHeld = false;
    } else if (millis() - buttonDownAt < LONG_PRESS_MS) {
      if (screen == LOCATE) {
        screen = CHAT;
      } else if (screen == CHAT) {
        screen = PRESET;
        preset = 0;
      } else if (++preset >= numPresets) {
        screen = LOCATE;
      }
    } else if (screen == PRESET) {
      sendPreset();
    } else {
      sendFindMe();
    }
    buttonDownAt = 0;
    drawScreen();
  }

  bool flashing = (int32_t)(millis() - flashUntil) < 0;
  digitalWrite(LED_PIN, flashing && (millis() / 150) % 2);
  static bool wasFlashing = false;
  static uint32_t lastFlashDraw = 0;
  if (flashing && millis() - lastFlashDraw > 400) {
    lastFlashDraw = millis();
    drawFlash();
  }
  if (wasFlashing && !flashing) drawScreen();
  wasFlashing = flashing;

  double lat, lon;
  int own = ownPos(lat, lon);
  // On the demo group anyone can read positions, so only test positions go out there.
  if ((own == 2 || (own == 1 && !demoGroup)) && (int32_t)(millis() - nextPosAt) >= 0) {
    char pkt[48];
    int k = snprintf(pkt, sizeof(pkt), "P %s %.6f %.6f", myId, lat, lon);
    if (k > 0) transmit(pkt, (size_t)k);
    nextPosAt = millis() + POS_EVERY_MS + random(0, 3000);
  }

  if ((int32_t)(millis() - nextReportAt) < 0) return;
  nextReportAt = millis() + REPORT_EVERY_MS;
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
  if (!flashing) drawScreen();
}

void loop() {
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

  if (rxFlag) {
    rxFlag = false;
    uint8_t frame[256];
    size_t len = radio.getPacketLength();
    int state = radio.readData(frame, len);
    radio.startReceive();
    if (state == RADIOLIB_ERR_NONE) receiveFrame(frame, len);
    else if (state != RADIOLIB_ERR_CRC_MISMATCH) Serial.printf("ERR radio rx %d\n", state);
  }

  serviceAcks();
  serviceLocation();
  serviceOutbox();
  serviceSetup();
  if ((peersDirty || sendersDirty) && millis() - savedAt >= SAVE_EVERY_MS) saveState();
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
