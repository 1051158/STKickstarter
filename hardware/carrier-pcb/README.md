# Buddy carrier board, Rev A

A 51.6 × 63.6 mm two-layer board that replaces the loose wires of the prototype. The Heltec Wireless Tracker is soldered on top as a module. The display, compass, side button and power switch each get a row of labelled wire pads.

**Status: first draft, never built.** Do the checks below before you order.

| File | What |
|---|---|
| `buddy-carrier.kicad_pro` | Open this in KiCad 10 |
| `output/schematic.pdf` | Schematic |
| `output/gerbers.zip` | For the board manufacturer |
| `output/bom.csv`, `output/positions.csv` | Parts and their positions, if the manufacturer also places the small parts |
| `generate.py`, `build.sh` | Made the files above. Running them again overwrites changes made in KiCad |

Pins follow `firmware-display/src/boards/board_heltec_tracker.h`, so the firmware needs no change.

## Battery path

`J1` battery → `Q1` (blocks a reversed battery) → `Q2` (on/off) → `J6` → short lead to the battery plug under the Heltec. The Heltec has no battery pin on its headers, so this lead is needed. It passes through the window in the board.

The slide switch connects `SW` to `GND` to turn the Buddy on. Charge with the switch on: when it is off, the charge current runs through the diode in `Q2` and the battery does not get full.

## Check before ordering

1. Distance between the two Heltec pin rows. The board uses 25.4 mm. The datasheet gives no number, and its drawing scales to about 25.2 mm.
2. Print the board at 100% on paper and lay the Heltec on it.
3. Place and height of the battery plug under the Heltec. The window is 14 × 41.5 mm.
4. Height of the parts under the Heltec. The header plastic leaves about 2.5 mm.
5. Whether the GY-271 has its own pull-ups. If not, fit `R4` and `R5` (4.7 kΩ).
6. Plus and minus of the battery plug against the marks at `J1`.

KiCad's electrical check and design-rule check give 0 errors. The warnings left are about the adapted transistor symbol and the footprints without an outline.

The pendant in `assets/3d/enclosure` does not fit this board yet: it needs to be about 5 mm wider and 2 to 3 mm thicker.

## Rebuild

`./build.sh freerouting-2.6.0.jar` (needs Java and [Freerouting](https://github.com/freerouting/freerouting)).
