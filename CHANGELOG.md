# Changelog

Newest first. Add a line under "Unreleased" in the PR that makes the change.

## Unreleased

### Added

- App for iPhone and Android, in Dutch and English. It replaces the website. Bluetooth now also works on iPhones.
- Invite links: share your group from the app. Name and PIN still work.
- The app opens and connects a device without internet, with what it remembers of your group.
- The app tells you when your device is out of date, or still in your old group.
- Lost mode ([#7](https://github.com/1051158/STKickstarter/issues/7)): the owner marks a device as lost, it locks its screen and keeps sending its location. Works over the radio, through a friend's device.
- Devices tell each other their name and colour over the radio, so nobody has to connect a phone again when a friend joins.
- Database: at most 10 people in a group, one group at a time, a colour per person, and who is lost.
- Pendant case Rev A, 67 × 69 × 21 mm without the loop: Blender model, STL files, renders (`assets/3d/enclosure/`). It fits the current hand-wired parts. It has a hole for a power switch and one for the side button. Nobody has printed it yet.
- Carrier board Rev A, 51.6 × 63.6 mm: schematic, layout and production files (`hardware/carrier-pcb/`). It adds battery reverse protection and a power switch. Nobody has built it yet, and the pendant case is too small for it.
- Drawings in Dutch (`docs/drawings/`): five A4 sheets of the case, a five-page document of the board and an A3 wiring poster.

### Changed

- The product is called Vindje.
- A name has at most 12 characters, because that is what fits on the device.
- The touch screen firmware is called `Vindje-XXXX` over Bluetooth. The website looks for `Buddy-XXXX`, so it can't connect to a device with this firmware. The app can.
- Connecting a phone again with the same group keeps the positions and the last message.

### Fixed

- A bad connection while the app renewed your sign-in could make you a new person, who was in no group.
- A color you picked only showed on your own phone. Your group and the devices get it now.
- A new name didn't reach your group.
- Friend number nine and ten in a group were left off the device without a warning.

### To measure before printing or ordering

- Heltec: distance between the pin rows, place and height of the battery plug.
- Display: distance between the holes, total thickness.
- Size of the battery, antenna, switch and button. Sheet 5 of the case drawings has room to fill these in.
- GPS reception with the display above the GPS antenna.
