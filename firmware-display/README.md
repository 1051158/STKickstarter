# SH KickStarter – firmware with the touch screen

One firmware for the **Heltec Wireless Tracker** that combines:

* the **LoRa firmware** from `../firmware` (chat, groups with AES-GCM encryption, GPS positions, find-me, preset messages, Bluetooth setup for the phone app, serial protocol for the Mac app), and
* the **touch-screen UI** from the Figma page **"High fi display"** (the rectangular "Recthoekig scherm" frames) on the 1.8" **ZJY180-TV2.0** (ST7735 display + XPT2046 touch).

The radio protocol, encryption, replay protection, Bluetooth setup (`Buddy-XXXX` + 6-digit code) and serial protocol are unchanged. Old boards running `../firmware`, the phone app (`frontend/lib/ble.ts`) and the Mac app keep working with it. The protocol is described in `../firmware/README.md`.

| PlatformIO env | Board | What runs |
|---|---|---|
| `heltec_tracker` (default) | Heltec Wireless Tracker V1.1 (PCB "HTIT-Tracker V1.2") | Everything |
| `heltec_tracker_builtin` | Heltec Wireless Tracker without the touch screen | Everything except the touch UI. The built-in 0.96" screen shows the GPS status (fix, satellites, HDOP), the board ID and the last friend heard. For testing GPS with a bare board |
| `esp32dev` | ESP32 DevKit | Screen only, with pretend LoRa data (two fake friends), for UI work |

## Pinout – Heltec Wireless Tracker

The LoRa firmware uses GPIO 5/6 for the ADXL345 tilt sensor, so the touch screen now uses the lines of the built-in 0.96" screen (GPIO 38–42, also on header J3). The firmware keeps the built-in screen in reset, so it ignores the traffic.

| ZJY180 pin | Tracker GPIO | Header | Notes |
|---|---|---|---|
| VCC | 3V3 | | |
| GND | GND | | |
| CLK | **41** | J3 | SPI clock (display + touch) |
| MOSI | **42** | J3 | SPI data out (display + touch) |
| RES | 7 | J3 | display reset |
| DC | **40** | J3 | display data/command |
| BLK | 37 | J2 | backlight (PWM) |
| MISO | 44 | J3 | SPI data in (touch) |
| CS1 | **26** | J3 | display chip-select (38 is the built-in screen's) |
| CS2 | **4** | J3 | touch chip-select |
| PEN | 17 | J3 | touch interrupt |
| NC | – | | leave unconnected |

**Bold** marks pins that changed from the screen-only version (CLK 26→41, MOSI 43→42, CS1 4→38, DC 6→40, CS2 5→4).

Other pins in use: ADXL345 SDA 5 / SCL 6, LoRa 8–14, GNSS 33–36, Vext 3, LED 18, USER 0. Pins 26 and 43 are still free.

### ESP32 DevKit (screen only)

CLK 18, MOSI 23, MISO 19, CS1 5, DC 27, RES 33, BLK 32, CS2 21, PEN 22.

### Built-in screen as GPS status screen

Both screens run at the same time. The touch screen shows the app; the built-in 0.96" screen shows the GPS status once a second: fix and satellites, HDOP, board ID and group, and the nearest friend with distance. They share CLK 41, MOSI 42 and DC 40, and each has its own chip-select: the touch screen on **26**, the built-in screen on 38.

* **Built-in text upside down:** set `BUILTIN_ROTATION` to `3` in `src/hal/display.cpp`.
* **Back to the old wiring** (CS1 on 38, built-in screen off): add `-D BUILTIN_STATUS=0` to `build_flags`.

## Build & upload

1. Open this folder (`firmware-display`) in VS Code with PlatformIO.
2. Choose the env **heltec_tracker** in the status bar.
3. **Build**, then **Upload**. The first build downloads LVGL, LovyanGFX, RadioLib, TinyGPSPlus and NimBLE.
4. If the upload doesn't start, hold **USER**, tap **RST**, release **USER**, and upload again.

On first boot you calibrate the touch (tap the arrows with a fingernail or stylus) and type your name.

## Screens

Built from the Figma page **"High fi display"**, frames **"Recthoekig scherm"**. These frames are exactly 128×160, so the positions in the code are the Figma positions. Text is 8 px (Montserrat), because the design's 4–7 px text can't be read on the panel.

**Swipe left/right:** Kompas ⇄ Contacten ⇄ Berichten. The three dots at the top show where you are.

| Screen | Figma | What it does |
|---|---|---|
| Naam | 137:417 | "Geef je device een naam". Tap the field (keyboard), tap the avatar or pencil for Kleur, then **Klaar >**. Max 12 characters, same as the app. If the phone app sets a name, this screen is skipped. |
| Kleur | 137:436 | "Kies een kleur". Tap or drag on the wheel, then **Bevestig**. The colour is read from the wheel's own pixels. |
| Kompas | 137:459 / 137:517 | You in the middle, friends as coloured dots. Inner ring = 25 m, middle = 100 m, outer = 400 m, edge = 1.6 km+. Tap a dot to see the name and distance in the pill. **Hold anywhere** for find-me: your friends' lights flash. North-up when standing still. While walking, the top of the screen is where you walk. |
| Contacten | 137:546 | Up to 10 friends around **Groep** (friends from the app + boards heard), each with a fixed colour from its board ID. Tap a friend: name in the pill. Tap the pill: Kompas with that friend picked. Tap **Groep**: the Groep screen. |
| Berichten | 137:614 / 137:667 | Group chat: received messages in green on the left (with the sender), yours in purple on the right (… sending, ✓ delivered, ! not delivered). **Kies bericht** opens the "Kies een bericht" panel. **Tap** a preset to send it, **hold** it to edit it, or tap **+ Eigen bericht** to type one. The red **Ik heb hulp nodig** also makes your friends' lights flash. |
| Groep | – | Not in Figma, same style. Join (group name + PIN) or **Nieuwe groep**, the PIN to share, **Groep verlaten**, **Mijn device** (to Naam), **Koppel telefoon**. |
| Koppel telefoon | – | Not in Figma. Bluetooth pairing with the phone app: `Buddy-XXXX`, the 6-digit code and the time left. Same as holding **USER** for 3 s. |

Incoming messages and "*naam* zoekt je!" pop up at the top of any screen.

LoRa only sends to the whole group, so Berichten is the group chat, like the "Berichten groep" frame. There are no 1-to-1 chats.

## How the pieces fit

| Old (`../firmware`) | Now |
|---|---|
| Built-in screen, button cycles locate / chat / preset | Touch screen: **Kompas**, **Berichten** |
| Long press = send preset / find-me | **Kies een bericht** panel; hold the **Kompas** for find-me |
| Hold USER 3 s = Bluetooth setup | Unchanged, plus **Groep → Koppel telefoon** |
| Group only from app / serial `GROUP` | Also **Deelnemen / Nieuwe groep** on the screen. The group ID and key come from SHA-256 of `"STKickstarter group\n" + NAME IN CAPITALS + "\n" + PIN`, so every board that types the same name and PIN is in the same group. |
| Name only from the app | Also on the Naam screen (stored in the same place) |

A group set by the phone app and a group typed on the screen are different groups, even with the same name. To mix phones and typed groups, let the web app use the same SHA-256 formula.

**Hold USER 10 s:** redo the touch calibration and reset your colour. Name, group, presets and the radio's frame counter stay. The counter must never go back, or other boards drop your messages as replays.

## GPS between buildings

When the UC6580 GNSS chip first sends data, the firmware tells it to use every satellite system it has (GPS, Galileo, BeiDou, GLONASS, SBAS, QZSS) on both L1 and L5 (`GNSS_CONFIG` in `core_lora.cpp`). The chip restarts to apply that, so the first fix comes a few seconds later. L5 only helps if the antenna also receives it.

Boards also send their real position on the demo group (`DE300001`), so two boards can be tested without setting up a group. The demo key is public: anyone with a board can read those positions. Set up your own group for real use.

A fix with an HDOP above `MAX_HDOP` (5) is skipped, because buildings then block most of the sky and the position jumps. The last good fix stands in for up to `KEEP_FIX_MS` (20 s). After that the board has no position until a good fix comes in. Both values are a first guess: tune them with two boards in a narrow street.

## Magnetometer (later)

`src/hal/heading.h/.cpp` is the place for it. Now it says "no magnetometer", and the Kompas works as described above. Once `heading_get()` returns a direction, the Kompas turns with you, also while you stand still. Nothing else has to change.

Connect it to the same I2C bus as the ADXL345 (SDA 5, SCL 6, 3V3, GND). The steps are in the comment at the top of `heading.cpp`: detect, calibrate, `atan2`, tilt compensation with the ADXL345, smoothing.

## Code structure

```
src/core/core.h         what the UI may ask the LoRa side (one place, no radio code in the UI)
src/core/core_lora.cpp  ../firmware/src/main.cpp, with the built-in screen drawing replaced
                        by "something changed" notifications + the core.h functions at the end
src/core/core_stub.cpp  pretend core for boards without LoRa (DevKit)
src/app/settings.*      name / presets / group for the screens (forwards to core), colour
src/app/people.*        friends + boards heard, with a colour each
src/app/chat.*          the last 12 chat messages (RAM)
src/boards/             pins per board
src/hal/                display + touch driver (LovyanGFX), LVGL glue, calibration,
                        heading (magnetometer, placeholder)
src/ui/                 theme (Figma colours), swipe navigation, keyboard, screens/
assets/, tools/         background + colour wheel exported from Figma -> src/ui/assets/*.c
```

When you change the LoRa firmware in `../firmware`, make the same change in `src/core/core_lora.cpp`. The top of that file lists what differs from the original.

## Picture or touch not right?

Settings at the top of `src/hal/display.cpp`:

* **Red and blue swapped:** `TFT_RGB_ORDER true`.
* **Colours negative:** `TFT_INVERT true`.
* **Picture shifted / noisy edge:** `TFT_OFFSET_X 2`, `TFT_OFFSET_Y 1`.
* **Stripes:** lower `TFT_SPI_FREQ` to 20 MHz, or use shorter wires.
* **Screen stays white:** check CS1 (26, or 38 with `BUILTIN_STATUS=0`) and CS2 (4), and that RES goes to 7, not 39.
* **Touch off:** hold USER for 10 s (or send `RECAL` over Serial) and run the 5-point calibration with a fingernail or stylus.
* **"ERR radio init" on serial:** the screen still works, but nothing goes out over LoRa. Check the antenna and the board version (V1.0 isn't supported).

### Hardware & wiring checklist for crisp resistive touch

The ZJY180-TV2.0 uses a 4-wire resistive XPT2046 overlay (not capacitive). To get the best possible hardware response:

1. **PEN pin (optional):** By default `platformio.ini` enables `-D TOUCH_NO_IRQ` (polls XPT2046 pressure over SPI in ~218 µs every 10 ms) so a loose `PEN` wire can never break touch. If you comment out `-D TOUCH_NO_IRQ` to use the `PEN` interrupt (GPIO 17), the firmware enables ESP32's internal ~45 kΩ pull-up and a **10 kΩ resistor from PEN to 3V3** is recommended.
2. **SPI signal integrity:** Keep jumper wires **under 15 cm**, run a **GND wire alongside CLK (41)**, and optionally add **33–47 Ω series resistors on CLK and MOSI** at the ESP32 side to prevent double-clocking on the XPT2046. (If long wires cause touch errors, add `-D TOUCH_SPI_FREQ=1000000` in `platformio.ini`.)
3. **Clean power:** Place **10 µF + 100 nF** decoupling capacitors across VCC/GND at the display module. If the ZJY180 board has a `662K` 3.3 V regulator with a solder jumper `J1`, bridge `J1` when powering from 3.3 V.
4. **Mechanics:** Peel off the shipping protective film, make sure any enclosure doesn't press on the panel edges (causes stuck `PEN=0`), and use a **fingernail or ~1 mm rounded stylus** (a flat soft fingertip spreads pressure over too much area).
5. **GPIO notes:** Never call `Serial0.begin()` with default pins (GPIO 44 is `MISO`). GPIO 26 (`CS1`) is safe on the Tracker's ESP32-S3**FN8** (no PSRAM), but conflicts with PSRAM CS on S3R2/S3R8 boards.

### Serial touch & performance diagnostics (115200 baud)

* `TOUCH STAT` — 5 s summary: poll count, max poll gap (loop stalls), SPI read µs, valid/rejected/integrity-error counts, lost taps, press & release latency from PEN ISR.
* `TOUCH RAW` — streams 5 s of raw `x y z1 z2 zStart zEnd spread PEN` at 20 Hz for tuning pressure thresholds.
* `TOUCH Z <on> <hold>` — live-tune pressure thresholds (defaults: `250` press, `140` hold).
* `TOUCH JITTER` — hold still for 3 s to measure σ and peak-to-peak noise in raw units and pixels (also compare backlight brightness 255 DC vs 200 PWM).
* `TOUCH SPI` — 200 reads of internal XPT2046 channels (`TEMP0/VBAT/AUX`) to verify MISO/SCLK wiring integrity.
* `TOUCH LOG on|off` — toggle live `# touch:` event logging at runtime.
* `TOUCH CAL` — run the 5-point calibration right away without rebooting.
* `LOOP STAT` — per-stage µs breakdown (`core_loop`, `heading_loop`, `lv_timer_handler`, DMA flush, `builtin_status`, `display_loop`) plus non-blocking radio task TX/queue stats.
* `RECAL` — clear saved calibration and reboot into the 5-point calibration.
* **`env:heltec_tracker_display_test`** — standalone hardware test (no LVGL/LoRa): 9-point accuracy check (error in px), calibrated drag trail, live PEN/Z readout, and tap-latency box.
