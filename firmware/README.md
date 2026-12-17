# Firmware

Firmware for the Heltec Wireless Tracker (V1.1 and V1.2, 863-928 MHz). Two boards send chat messages to each other over LoRa, with no Wi-Fi or internet. Bluetooth is only used to set a board up, see [Setup over Bluetooth](#setup-over-bluetooth). A small Mac app in [`chat/`](chat/) shows one chat per board, with sent, delivered and read ticks. Each board also shares its GPS position, and its screen shows how far away the other board is and an arrow pointing to it.

This is the first step for [#3](https://github.com/1051158/STKickstarter/issues/3) (offline messaging), [#5](https://github.com/1051158/STKickstarter/issues/5) (friends' locations) and [#6](https://github.com/1051158/STKickstarter/issues/6) (pointing to a friend). It handles two boards and doesn't route messages through other boards yet. Boards only talk within their own closed group, see [Groups](#groups).

## What you need

- Two Heltec Wireless Trackers with the LoRa antenna screwed on. Never power a board without its antenna: transmitting into nothing can damage the radio.
- USB-C cables to a Mac.
- [PlatformIO](https://platformio.org) to build and flash: `pipx install platformio`. The first build downloads the ESP32 toolchain into `~/.platformio`, roughly 1 GB.
- Python 3 for the chat app (macOS has it once the Xcode command line tools are installed).

## Flash the boards

Plug in both boards and list their ports:

```sh
ls /dev/cu.usbmodem*
```

From this folder, flash each port:

```sh
pio run -t upload --upload-port /dev/cu.usbmodem83201
pio run -t upload --upload-port /dev/cu.usbmodem83301
```

If an upload can't connect, put that board in download mode by hand. Hold the USER button, press and release RST, then release USER. Upload again, then press RST once to start the new firmware.

## Chat between the boards

With both boards plugged in:

```sh
chat/run.sh
```

The first run creates a Python environment in `chat/.venv`. The app finds the boards by themselves and opens a chat page in your browser. Type in one pane and the message shows up in the other.

- One tick: the board sent the message over the radio.
- Two grey ticks: the other board received it and confirmed.
- Two white ticks and "Read": someone clicked into the other board's chat.
- "Not delivered": no confirmation after 4 tries, about 7 seconds. Usually the other board is off or out of range.

Opening the app restarts both boards, which takes about 2 seconds.

Under each message you'll see the signal. RSSI is how loud the signal arrived, in dBm. 0 is very loud, and LoRa still decodes around -120 to -130 dBm. Two boards on a desk show about -30. SNR is how far the signal stands above the background noise, in dB. Above 0 is clean, and the chip reports at most about +13.

## Find your friend

The board starts on the locate screen. A short press on the USER button goes to the next screen: locate, chat, then one screen per preset message, then back to locate. An incoming message switches to the chat screen by itself.

The locate screen shows the other board's name if it is one of your friends (see [Setup over Bluetooth](#setup-over-bluetooth)), otherwise its ID, then the distance, the compass direction (for example `40 NO`) and how many seconds ago its position came in. After a restart it shows the friend's last saved position with `voor herstart` in red, because the board has no clock to tell how old it is. The next position from the friend replaces it. The bottom line shows the GPS state: `GPS sat 9` means a fix with 9 satellites, `GPS zoekt 3` means it's still searching and sees 3. GPS needs a view of the sky. Indoors it often finds satellites but no fix, and the first fix outside can take a minute or two.

The board has no compass, so it can't tell which way you're holding it. The arrow therefore works in two ways:

- Standing still, a cyan arrow with an `N` shows the direction on a map. Hold the board with the top of the screen pointing north and the arrow points to your friend.
- Walking faster than 2 km/h, a green arrow marked `loop` uses the direction you're walking in. The top of the screen is then straight ahead.

The Mac app shows the same under each board's header: the friend's distance and direction with a small compass, the GPS satellites and accuracy, and a Find button that makes the other board flash.

Closer than 15 metres the screen shows `Dichtbij` instead of an arrow, because GPS is only accurate to a few metres. On the locate or chat screen, hold the USER button for a second to make the other board flash yellow for 10 seconds, so you can spot your friend.

The chat screen shows the board's name and ID (for example `Anna  ID 0E58`), its group (`Groep 1A2B3C4D`, or `Groep demo, stel groep in`), message counts, the last signal and the last message it received, with the sender's name if it is a friend. The last message stays after a restart.

## Tilt sensor (optional)

A GY-291 board with an ADXL345 accelerometer tells how the board is tilted. It can't tell which way the board faces: an accelerometer feels gravity, and gravity points down no matter which way you turn. For the facing direction it needs a magnetometer as well (issue #26). The tilt then corrects the compass when you hold the board at an angle.

Wiring, with the USB cable unplugged:

| GY-291 | Wireless Tracker |
|---|---|
| GND | GND |
| VCC | 3V3 |
| CS | 3V3 (selects I2C) |
| SDA | GPIO 5 |
| SCL | GPIO 6 |
| SDO, INT1, INT2 | not connected |

The usual I2C pins 41 and 42 already drive the screen, so the sensor uses 5 and 6. To use other free pins, change `ACCEL_SDA` and `ACCEL_SCL` in `src/main.cpp`. The board works the same without the sensor.

At start-up the serial output shows `# tilt sensor ADXL345 at 0x53` when it finds the sensor (0x1D if SDO is wired to 3V3). After that every report adds a line `TILT <x> <y> <z> <pitch> <roll>`: the acceleration in g and the tilt in degrees. Flat on a table with the sensor's chip facing up, it reads about `TILT 0.00 0.00 1.00 0 0`. Typing `TILT` asks for a reading at once and looks for the sensor again; `TILT none` means it doesn't answer, so check the wiring. Watch the output with:

```bash
pio device monitor -b 115200
```

## Saved data

A board keeps its data when the power goes. It saves in flash (NVS, the same place as the group):

- the group,
- the board's name and its friends,
- the other boards' last positions and signal,
- the last message it received,
- its own frame counter and the highest counter it heard from each other board (see [Replays](#replays)).

The last message is saved when it arrives. Positions are saved right away when a new board shows up, otherwise at most once a minute, because flash wears out after about 100,000 erases. In normal use that is about 120 writes an hour, mostly positions. Changing group wipes the positions and the last message. The replay table is kept per group, so rejoining an old group brings its counters back and its old packets stay out.

To see it work on two boards, run `chat/.venv/bin/python demo/saved.py` (close the Mac app first). It cuts the power of each board in turn through the USB reset line and checks what comes back.

## Preset messages

You can send a message without the Mac app. Press the USER button briefly until the screen shows `Bericht 1/6`, then keep pressing to step through the presets. Out of the box these are the six defaults: `Waar ben je?`, `Kom naar mij`, `Wacht op mij`, `Alles goed`, `Bij de bar` and `Ga naar huis`. The app can replace them over Bluetooth with up to 8 of your own (see [Setup over Bluetooth](#setup-over-bluetooth)). Hold the button for a second to send the one on screen. The screen then shows `Versturen...`, `Afgeleverd` once the other board confirms, or `Niet afgeleverd` after 4 tries.

The other board shows the message on its chat screen. If a board is plugged into the Mac app, the message also appears in its chat pane with the usual ticks. In the Mac app, the `Presets` menu next to each message box sends the same six with one pick, and leaves whatever you were typing in the box.

The defaults live in `DEFAULT_PRESETS` in `src/main.cpp`, with a copy in `PRESETS` in `chat/index.html`. Change both together. A preset can be up to 26 characters: the board shows 13 per line, so a longer one breaks at its last space before the 13th character and goes onto a second line. Presets written over Bluetooth only change the board, not the Mac app's menu. The web app keeps each group's presets (any member can edit them on the group screen) and writes them to the board during Connect. A new group starts with the same six, set as the column default in `supabase/migrations/20261204130000_room_presets.sql`.

Without GPS you can still test on a desk: type `SETPOS <lat> <lon>` in a serial monitor (or use the test position in the Mac app) to give a board a pretend position, and `SETPOS off` to go back to GPS. With one board set to `52.3731 4.8925` and the other to `52.3776 4.8925`, the boards show 500 m at 0° (north) and 180° (south).

A tilt-compensated compass (#26) makes the arrow work standing still, without holding the board north.

## Groups

A board only hears boards in its own group. A group is a 4-byte group ID and a 16-byte AES-128 key. Every radio packet is encrypted with the group key, so a board in another group, or a LoRa receiver nearby, sees only the group ID and random-looking bytes.

A board starts in a built-in demo group (`DE300001`), with the ID and key fixed in `src/main.cpp`. That key is public, so on the demo group a board sends no real GPS positions: anyone could read them. Test positions from `SETPOS` still go out, and the locate screen shows `Stel groep in` as a hint. Set a group over Bluetooth (see [Setup over Bluetooth](#setup-over-bluetooth)) or over serial:

- `GROUP <id> <key>` joins a group: the ID as 8 hex characters, the key as 32. The board stores it, so it stays after a restart.
- `GROUP demo` goes back to the demo group.

The board answers `GROUP <id>`, also at start and after `INFO`. It never prints the key. Changing group forgets the other boards' positions and the last message, and fails any message still waiting to go out. Give both boards the same ID and key, for example with a random group:

```sh
python3 -c "import os; print('GROUP', os.urandom(4).hex().upper(), os.urandom(16).hex())"
```

To see it work on two boards, run `chat/.venv/bin/python demo/groups.py` with both plugged in (pass the two ports if they differ from the default). It checks that a message gets through within one group, that a board in another group or with a wrong key gets nothing, and puts both boards back on the demo group at the end. Close the Mac app first, because only one program can hold a port.

A message counts as delivered when the first board in the group confirms it. In a group of more than two, the other members' confirmations come later.

### Replays

Someone in range can record a packet and send it again later. The boards drop these: every packet carries a frame counter inside the encryption, and a board drops a packet whose counter isn't higher than the last one it heard from that sender. It prints `REPLAY <from> <counter>`.

- The sender saves its counter in blocks of 256, so it writes flash about once every 256 packets (roughly once an hour with positions every 15 seconds). After a restart it carries on from the next block, so it never reuses a counter.
- The receiver saves the highest counter per sender right away for messages, read receipts and find-mes, and at most once a minute for positions and confirmations. A replay of those right after a power cut does nothing harmful: the outbox is empty after a restart, so an old confirmation matches nothing, and an old position is less than a minute old.
- A board remembers 16 senders. Groups of more than 16 boards aren't covered yet: the sender heard longest ago drops out of the table, and its old packets get through again.
- If a board's flash is erased, its counter starts again at 0 and the others drop its packets until they move to a group they haven't used before.

## Setup over Bluetooth

A phone or laptop can give a board its group, its own name and the names of its friends over Bluetooth LE ([#7](https://github.com/1051158/STKickstarter/issues/7)). Setup is off by default, so the board doesn't advertise.

The firmware with the touch screen ([`firmware-display`](../firmware-display/README.md#names-colours-and-lost-mode)) adds three characteristics and calls itself `Vindje-<ID>`. The rest is the same.

To open the setup window, hold the USER button for 3 seconds, or send `SETUP on` over serial. The board then advertises as `Buddy-<ID>` (for example `Buddy-0E58`) for 2 minutes and shows a random 6-digit code on its screen. Over serial it prints `SETUP open`, but not the code. The client connects and writes that code to the unlock characteristic. Before that, the board ignores every write and prints `SETUP locked`. Reads of the name and friends come back empty until then too. The board takes one connection at a time and drops a second one right away, only that connection may read or write after the code, and it clears the name, friends and presets it sent when the client disconnects. (The framework's own config allows 3 connections and overrides a build flag, so the limit is kept in the firmware itself.) After three wrong codes the window closes.

The window closes, and the board prints `SETUP closed`, when:

- the client that entered the code disconnects after a write was accepted,
- the 2 minutes are up,
- a client wrote three wrong codes,
- `SETUP off` comes in over serial.

Sending `SETUP on` while the window is open keeps the same code and gives it another 2 minutes. Each new window gets a new code.

All characteristics need an encrypted link. The client pairs with LE Secure Connections using Just Works, so there is nothing to type for the pairing itself, and the board stores the bond.

| Characteristic | UUID | Access | Format |
|---|---|---|---|
| Service | `424f0001-ceeb-4013-a183-aeb2de5dbed2` | | |
| Unlock | `424f0002-ceeb-4013-a183-aeb2de5dbed2` | read, write | Write the 6 digits from the screen as ASCII, for example `042917`. Reads 1 when unlocked, 0 when not |
| Group | `424f0003-ceeb-4013-a183-aeb2de5dbed2` | write only | 20 bytes: the 4-byte group ID, then the 16-byte AES key. The demo group's own ID and key go back to the demo group |
| Name | `424f0004-ceeb-4013-a183-aeb2de5dbed2` | read, write | The board's own name, 0 to 12 printable ASCII characters. Empty clears it |
| Friends | `424f0005-ceeb-4013-a183-aeb2de5dbed2` | read, write | Up to 8 lines joined by a newline, each a board ID (4 hex characters), a space and a name of 1 to 12 printable ASCII characters, for example `A740 Bram`. Empty clears the list |
| Presets | `424f0006-ceeb-4013-a183-aeb2de5dbed2` | read, write | 1 to 8 lines joined by a newline, each 1 to 26 printable ASCII characters. Empty brings back the six defaults |

A group write works exactly like the serial `GROUP` command, through the same function: it is stored, the board forgets the other boards' positions and the last message, and it prints `GROUP <id>`. The key can't be read back over Bluetooth and never appears on serial. A write with the wrong length or with characters outside printable ASCII is ignored, and the board prints `SETUP bad value`. Name, friends and presets are saved in flash right away and printed as `NAME <name>`, `FRIEND <id> <name>` and `PRESETTEXT <number> <text>` lines, also after `INFO`. Radio packets and the other serial lines keep using board IDs.

For automated tests, `SETUP code` prints `SETUP code <6 digits>` while the window is open. Anyone with the serial port has the board in their hands anyway, so this gives nothing away that the screen doesn't.

To see it work on two boards, run `chat/.venv/bin/python demo/setup.py` from Terminal.app or iTerm, with both boards plugged in and the Mac app closed. First install its Bluetooth library with `chat/.venv/bin/pip install bleak`, and allow the terminal app under System Settings > Privacy & Security > Bluetooth. Without that permission macOS stops Python as soon as it touches Bluetooth. The demo checks that a closed board doesn't advertise, that a wrong code is refused, sets up both boards with a new random group, a name and each other as friend, checks that the group can't be read, restarts both boards, sends a message in the new group and cleans up back to the demo group with no name or friends. It also writes four presets to one board (after one that is too long, which the board must refuse) and checks that they survive the restart, while the other board keeps the defaults.

A Mac or phone that paired with a board remembers its list of characteristics. When a firmware update adds one, as this one adds Presets, the board sends a Service Changed indication once, but macOS kept its old list in testing. Then remove the board under System Settings > Bluetooth (Forget This Device) and pair again.

What this doesn't cover:

- Just Works pairing has no protection against a man in the middle. Someone within Bluetooth range during the 2-minute window could sit between the phone and the board. The code on the screen keeps out clients that can't see the board, but it doesn't protect the link itself.
- iPhone browsers have no Web Bluetooth, so a web page can't do the setup on an iPhone. That needs an app.
- The client chooses the group key. Making and sharing a key between friends' phones is up to the app.

## Radio settings

| Setting | Value |
|---|---|
| Frequency | 869.525 MHz (EU868, sub-band 869.4-869.65 MHz, 10% duty cycle) |
| Bandwidth, spreading factor, coding rate | 125 kHz, SF7, 4/5 |
| Sync word | 0x12 (private, so LoRaWAN gateways ignore it) |
| Transmit power | 2 dBm |

The transmit power is low on purpose because the boards sit close together. Raise `TX_DBM` in `src/main.cpp` for range tests. The chip goes up to 22 dBm, and this sub-band allows up to 27 dBm ERP in the Netherlands. A 180-character message is on air for about 0.36 seconds, so normal chatting stays far below the 10% duty cycle.

## How it works

Each board takes a 4-character ID from its chip's MAC address. The Mac app and the board talk over USB serial at 115200 baud, one command per line:

| From | Line | Meaning |
|---|---|---|
| Mac | `INFO` | Ask for the board ID |
| Mac | `SEND <n> <text>` | Send message number n |
| Mac | `READ <from> <n>` | Message n from board `<from>` was read |
| Board | `ID <id>` | Board ID, also printed at start |
| Board | `SENT <n>` | Message n went out over the radio |
| Board | `DELIVERED <n> <rssi> <snr>` | The other board confirmed message n |
| Board | `FAILED <n>` | No confirmation after 4 tries |
| Board | `MSG <from> <n> <rssi> <snr> <text>` | Incoming message |
| Board | `READ <from> <n>` | The other board read message n |
| Board | `ERR <text>` | Something went wrong |
| Board | `PRESET <n> <text>` | The user sent preset message n with the button. Numbers start at 100000, so they never clash with the Mac app's 1 to 65535 |
| Mac | `FINDME` | Make the other board flash |
| Mac | `SETPOS <lat> <lon>` or `SETPOS off` | Set or clear a test position |
| Board | `GPS <fix> <sats> <lat> <lon> <kmh> <course> <hdop>` | Own position every 2 seconds. Fix is 0 (none), 1 (GPS) or 2 (test position) |
| Board | `PEER <id> <lat> <lon> <age_s> <dist_m> <bearing> <rssi> <snr>` | The other board's position every 2 seconds. Distance and bearing are -1 without an own position. Age is -1 for a position saved before a restart |
| Board | `FINDME <from>` | The other board asked to be found, this board flashes |
| Board | `FINDSENT` | This board sent a find-me request |
| Mac | `GROUP <id> <key>` or `GROUP demo` | Join a group (8 and 32 hex characters) or go back to the demo group |
| Board | `GROUP <id>` | The group this board is in, at start, after `INFO` and after a change |
| Board | `FOREIGN <id> <rssi> <hex>` | A packet from group `<id>` was dropped. Shows its first 24 bytes |
| Board | `BADTAG <rssi>` | A packet with our group ID but the wrong key, or damaged, was dropped |
| Board | `ERR bad group` | The `GROUP` command wasn't 8 and 32 hex characters, or `demo` |
| Board | `LAST <from> <text>` | The last message this board received, at start and after `INFO`, also after a restart |
| Board | `REPLAY <from> <counter>` | A packet whose frame counter wasn't new was dropped |
| Mac | `SNIFF on` or `SNIFF off` | Test tool: print every received packet as `RAW <hex>`, before any check |
| Mac | `RAWTX <hex>` | Test tool: send these bytes over the radio as they are. `ERR bad frame` if they aren't hex |
| Mac | `SETUP on` or `SETUP off` | Open or close the setup window |
| Mac | `SETUP code` | Test tool: print the setup code. `ERR setup closed` when there is no window |
| Board | `SETUP open` or `SETUP closed` | The setup window opened or closed |
| Board | `SETUP code <code>` | The setup code, only after `SETUP code` |
| Board | `SETUP unlocked`, `SETUP wrong code`, `SETUP locked`, `SETUP bad value` | The client wrote the right code, a wrong code, a value before unlocking, or a value in the wrong format |
| Board | `NAME <name>` | The board's own name, at start, after `INFO` and after a change. Not printed without a name |
| Board | `FRIEND <id> <name>` | One line per friend, at start, after `INFO` and after a change |

Over the radio a board sends `M <from> <n> <text>` for a message. The receiver answers with `A <receiver> <from> <n>` to confirm and later `R <reader> <from> <n>` for read. A sender keeps one message in flight at a time and retries it until it gets the confirmation, so messages arrive in order. The receiver drops retries it already showed.

A board with a position sends `P <from> <lat> <lon>` every 15 to 18 seconds, about 110 ms on air, and `F <from>` for find-me. These aren't confirmed: a lost position is replaced by the next one.

Each of these text packets goes over the radio behind a 4-byte frame counter (little-endian), encrypted with AES-128-GCM:

| Bytes | Field |
|---|---|
| 4 | Group ID, not encrypted, so other groups can drop the packet straight away. It is checked by the tag |
| 12 | Nonce, random for every packet |
| 4 + as long as the text | The encrypted frame counter and text packet |
| 16 | Tag, which proves the packet came from someone with the group key and wasn't changed |

That adds 36 bytes, about 52 ms on air at SF7, to every packet. A board drops packets shorter than 36 bytes, packets for another group (`FOREIGN`), packets whose tag doesn't match (`BADTAG`) and replays (`REPLAY`).

The GPS chip (UC6580) sends its data over a serial line on GPIO 33 and 34. The firmware reads it with [TinyGPSPlus](https://github.com/mikalhart/TinyGPSPlus), which also works out distance and bearing.

The pins come from the Meshtastic [`heltec_wireless_tracker` variant](https://github.com/meshtastic/firmware/blob/master/variants/esp32s3/heltec_wireless_tracker/variant.h). V1.0 boards differ: their backlight is on GPIO 45 and they switch the screen power on with LOW instead of HIGH. This firmware doesn't support V1.0.
