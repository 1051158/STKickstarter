# Decisions

What we decided about the product, and why. Newest feature at the bottom. Add a line when a decision is made, also when it replaces an older one.

## Hardware (parked until the parts are measured)

| Date | Decision | Why |
|---|---|---|
| 2026-12-17 | The case is a pendant you can wear on a cord or key ring. | Small enough to keep on you all day. |
| 2026-12-17 | The extra side button stays, and there is a power switch. | The button opens setup and wakes the screen. |
| 2026-12-17 | For the end of January: working devices with the current hand wiring in a printed case. The carrier board is an extra. | The result then doesn't depend on a board nobody has built before. |

## Way of working

| Date | Decision | Why |
|---|---|---|
| 2026-12-17 | We finish one feature completely before we start the next. | Keeps the work clear. |

Order: setup and groups (#7), messages (#3), locations (#5), compass (#6, #44), device screens (#8), battery life (#9), then the extras: timetable (#11), map (#13), emergency message (#12), drink counter (#15).

## Setup and groups (#7)

| Date | Decision | Why |
|---|---|---|
| 2026-12-17 | Setup has to work on iPhones too. | Safari has no Bluetooth, so half of the users could not set up their device. |
| 2026-12-17 | One real app for iPhone and Android, built with Expo. | Only a real app can use Bluetooth on an iPhone. |
| 2026-12-17 | The app replaces the website. The site stays online until the app works. | One thing to maintain. |
| 2026-12-17 | The product is called **Vindje**. | "Vind je" plus "vriendje". The Dutch market comes first. Checked with a quick web search only, not in the trademark registers. Other ideas: Palpass, Crewkey, Kompaan (a beer brand). |
| 2026-12-17 | Friends join with an invite link. Group name and PIN stay as a backup. | One tap from a WhatsApp group. |
| 2026-12-17 | A group has at most 10 people. | That fits on the small screen. |
| 2026-12-17 | You are in one group at a time. | It is always clear who sees your location. |
| 2026-12-17 | The app is in Dutch, and in English when the phone is not set to Dutch. | Dutch market first. |
| 2026-12-17 | Lost mode: you mark your own device as lost on your phone. It locks its screen but keeps sending its location, and your group sees it on the compass. Your phone unlocks it. | A finder sees nothing, nobody else has to reconnect, and the group can go and get it. It only works when the device is on and in range. |
