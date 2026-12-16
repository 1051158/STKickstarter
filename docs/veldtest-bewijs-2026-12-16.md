# Veldtest & Optimalisatie Bewijsdocument — STKickstarter Hardware Prototype

**Datum:** 16 december 2026 (`12:20:11` – `12:30:52` CET)  
**Locatie:** Buitentest Rotterdam centrum (rond `51.9168° N, 4.4840° E`)  
**Firmware-branch:** `perf/power-optimization` (geïsoleerd op `main` `901c249` / PR #45, eindcommit `b35e350`)  
**Ruwe bronlog (721 regels):** [`fieldtest-elisa-2026-12-16.log`](fieldtest-elisa-2026-12-16.log)

![Fysieke testopstelling: Heltec Wireless Tracker met 1.8" ZJY180 touchscreen, LoRa-antenne en GY-271 magnetometer](opstelling-2026-12-16.jpg)

---

## 1. Testopstelling & Hardwareconfiguratie

Beide prototypes waren hardwarematig en softwarematig identiek opgebouwd:

| Onderdeel | Specificatie |
|---|---|
| **Microcontroller & Radio** | 2× Heltec Wireless Tracker V1.1 (`HTIT-Tracker V1.2`, ESP32-S3FN8, SX1262 LoRa, UC6580 dual-band GNSS) |
| **Extern scherm & touch** | 2× 1.8" `ZJY180-TV2.0` (128×160 ST7735S + XPT2046 resistief touchscreen) in 3D-geprinte behuizing |
| **Intern 0.96" scherm** | Permanent in hardware-reset en uitgeschakeld (`RESX=LOW`, `BL=0`, `CS=HIGH`) |
| **Oriëntatiesensor** | 2× `GY-271` magnetometer (`QMC5883P` op I2C-adres `0x2C`, SDA GPIO 5 / SCL GPIO 6) |
| **LoRa-instellingen** | `869.525 MHz` (EU868 g3), `SF7`, `BW 125 kHz`, `CR 4/5`, **`22 dBm`**, AES-128-GCM groep `DE300001` |
| **Bordje 1 (monitor)** | ID `A740` (*Elisa*), via USB-C aan laptop (`/dev/cu.usbmodem101`, 115200 baud continue timestamped logging) |
| **Bordje 2 (mobiel)** | ID `0E58` (*Psxvcv*), mobiel gevoed via externe powerbank |
| **Power-profiel tijdens test** | `PWR MODE perf` (240 MHz, scherm permanent aan, GPS altijd actief, geen light sleep) |

---

## 2. Samenvatting Veldtestresultaten

| Testonderdeel | Resultaat | Gemeten bewijs uit ruwe log |
|---|---|---|
| **Offline GPS-fix (`A740` Elisa)** | **Geslaagd** | Eerste koude fix om `12:24:15` (10 sats, HDOP `1.6`); piek **20 satellieten**, beste **HDOP `0.9`** (`12:27:20`), 174 live fixes |
| **Offline GPS-fix (`0E58` mobiel)** | **Geslaagd** | Eerste live positie ontvangen om `12:22:50` (`51.916773, 4.483365`); in totaal **27 unieke live positiepakketten** (`age=0`) ontvangen |
| **Afstand & richting berekening** | **Geslaagd** | Live gevolgd van **2 m** (naast elkaar) tot **48 m** (`12:26:09` en `12:30:50`); peiling volgde verplaatsing continu (`238° → 268° → 317° → 155° → 352° → 10°`) |
| **LoRa-signaalkwaliteit (22 dBm)** | **Geslaagd** | `RSSI` tussen **`-22 dBm`** (dichtbij, `SNR +13.5 dB`) en **`-86 dBm`** (48 m buiten, `SNR -2.0 dB` — ruim binnen SF7-bereik tot ca. `-123 dBm`) |
| **Offline LoRa-berichten (touchscreen)** | **Geslaagd (4/4)** | **100% afgeleverd** (2 presets + 2 zelf getypte berichten), gemiddelde ACK-latenty **~410 ms** |
| **GY-271 Kompas (`QMC5883P`)** | **Geslaagd** | Op beide bordjes automatisch herkend op `0x2C`; `A740` gekalibreerd (`heading 273°–276°`), standby-modus (~2–3 µA) en 50 Hz actieve ODR geverifieerd |
| **Touchscreen-bediening** | **Geslaagd na fix** | Na heractiveren `-D TOUCH_NO_IRQ` (`b35e350`): `94 reads/s`, `avg 241 µs`, **0 SPI-bitfouten**, 4/4 berichten direct vanaf het scherm getypt en verstuurd |

---

## 3. Gedetailleerde Logbewijzen (uit `fieldtest-elisa-2026-12-16.log`)

### 3.1 GPS-fix, Satellieten & Onderlinge Afstand
```text
[12:22:50.260] PEER 0E58 51.916773 4.483365 0 -1 -1 -50 12.0      # Eerste live GPS-pakket van 0E58 (mobiel)
[12:24:15.013] GPS 1 10 51.916641 4.484033 1.1 0 1.6              # Eerste koude GPS-fix op A740 (10 sats, HDOP 1.6)
[12:24:26.832] PEER 0E58 51.916736 4.483666 0 37 238 -52 12.0     # Eerste berekende afstand (37 m, 238° WZW)
[12:26:09.643] PEER 0E58 51.916783 4.483485 0 48 256 -86 -2.0     # Maximale gemeten testafstand (48 m, RSSI -86 dBm)
[12:27:15.822] GPS 1 20 51.916922 4.484192 0.8 0 1.1              # Piek aantal satellieten (20 sats)
[12:27:20.100] GPS 1 20 51.916928 4.484177 0.5 0 0.9              # Beste HDOP (0.9)
[12:29:43.059] PEER 0E58 51.916957 4.484024 0 2 153 -22 12.0      # Dichtbij (2 m, RSSI -22 dBm)
[12:30:50.286] PEER 0E58 51.917020 4.483958 0 48 10 -22 12.8      # 48 m op 10° NNO
```

### 3.2 Afgeleverde LoRa-berichten vanaf het Touchscreen (AES-128-GCM)

| Tijd (TX → ACK) | Type | Berichttekst | Status | RSSI | SNR | Round-trip |
|---|---|---|---|---:|---:|---:|
| `12:29:50.798` → `12:29:51.208` | Preset (`100000`) | `Kom naar het podium` | `DELIVERED` | `-23 dBm` | `+12.5 dB` | **410 ms** |
| `12:29:58.138` → `12:29:58.548` | Preset (`100001`) | `Hoi van de app` | `DELIVERED` | `-22 dBm` | `+13.2 dB` | **410 ms** |
| `12:30:11.591` → `12:30:12.001` | Zelf getypt (`100002`) | `Ffftiup` | `DELIVERED` | `-23 dBm` | `+12.5 dB` | **410 ms** |
| `12:30:23.607` → `12:30:24.016` | Zelf getypt (`100003`) | `J` | `DELIVERED` | `-22 dBm` | `+13.2 dB` | **409 ms** |

```text
[12:29:50.798] PRESET 100000 Kom naar het podium
[12:29:50.798] SENT 100000
[12:29:51.208] DELIVERED 100000 -23 12.5
[12:29:58.138] PRESET 100001 Hoi van de app
[12:29:58.139] SENT 100001
[12:29:58.548] DELIVERED 100001 -22 13.2
[12:30:11.591] PRESET 100002 Ffftiup
[12:30:11.591] SENT 100002
[12:30:12.001] DELIVERED 100002 -23 12.5
[12:30:23.607] PRESET 100003 J
[12:30:23.607] SENT 100003
[12:30:24.016] DELIVERED 100003 -22 13.2
```

*(Daarnaast slaagde de voorafgaande LoRa-ping `0E58 → A740`: `MSG 0E58 1 -24 12.2 Veldtest ready!` → `DELIVERED 1 -23 12.0`, en Find-Me `FINDSENT` liet `A740` 10 s knipperen.)*

---

## 4. Videobewijs, Key Frames & Audio-transcripties

Tijdens de buitentest bij het **Maritiem Museum Rotterdam** zijn twee 4K-video's opgenomen (`IMG_3712.MOV` en `IMG_3713.MOV`). Omdat de ruwe `.MOV`-bestanden (136,5 MB en 197 MB) te groot zijn voor Git, zijn de **volledige audiotracks (`.m4a`)**, **metadata**, **geselecteerde key frames (`.jpg`)** en **woord-voor-woord transcripties** direct aan dit bewijsdossier toegevoegd en gesynchroniseerd met de seriële log.

### 4.1 Video-metadata

| Bronbestand | Opnametijd (CET) | Duur | Resolutie | GPS-tag (iPhone) | Geëxtraheerde audio |
|---|---|---:|---|---|---|
| `IMG_3712.MOV` (136,5 MB) | `12:25:40` – `12:26:23` | `43,5 s` | `2160×3840` (4K) | `51.9171° N, 4.4841° E` | [`media/IMG_3712_audio.m4a`](media/IMG_3712_audio.m4a) |
| `IMG_3713.MOV` (197,0 MB) | `12:29:34` – `12:30:35` | `61,0 s` | `2160×3840` (4K) | `51.9170° N, 4.4840° E` | [`media/IMG_3713_audio.m4a`](media/IMG_3713_audio.m4a) |

---

### 4.2 Video 1 (`IMG_3712.MOV`) — Live GPS & Kompas Looptest (`12:25:40` – `12:26:23`)

**Audio-transcriptie ([`IMG_3712_audio.m4a`](media/IMG_3712_audio.m4a)):**
> * **`00:01`** — *"Oké, we zien een tweede stipje rechts van mij. En daar is het tweede apparaat."*
> * **`00:11`** — *"Dus dat is een test die slaagt. En als jij gewoon eens even, weet ik veel, richting die boom gaat bewegen..."*
> * **`00:22`** — *(Elisa op afstand)* *"Hé! Bij mij ga je verder weg."*
> * **`00:37`** — *"Oh, waar is Elisa heen?"* — *"Ze is achter de auto, daar."* — *"Oh, helemaal daar."*

**Key frames (gesynchroniseerd met `fieldtest-elisa-2026-12-16.log`):**

| Tijd (video / klok) | Key frame | Wat er te zien is & koppeling met seriële log |
|---|---|---|
| `00:01` (`12:25:41`) | ![Kompas met tweede stip](media/IMG_3712_t01s.jpg) | Kompas-scherm met eigen paarse stip, peer-stip rechts, groene batterij-badge (`100%+`), LoRa-antenne en GY-271 magnetometer. Log: `PEER 0E58 ... 39m 262° -53 dBm`. |
| `00:06` (`12:25:46`) | ![Tweede prototype op powerbank](media/IMG_3712_t06s.jpg) | Elisa buiten aan het water met het tweede rode prototype gevoed door een groene powerbank. |
| `00:31` (`12:26:11`) | ![Stip beweegt verder op kompas](media/IMG_3712_t31s.jpg) | Terwijl Elisa wegloopt schuift de peer-stip zichtbaar verder naar buiten op de kompasring. Log (`12:26:09`): `PEER 0E58 ... 48m 256° -86 dBm`. |
| `00:41` (`12:26:21`) | ![Locatie Maritiem Museum](media/IMG_3712_t41s.jpg) | Buitenshot richting Maritiem Museum Rotterdam waar Elisa achter de auto/bus staat (~48 m afstand met obstakels ertussen). |

---

### 4.3 Video 2 (`IMG_3713.MOV`) — Touchscreen UI, Live LoRa-berichten & Toetsenbord (`12:29:34` – `12:30:35`)

**Audio-transcriptie ([`IMG_3713_audio.m4a`](media/IMG_3713_audio.m4a)):**
> * **`00:00`** — *"Oké, we gaan nu naar de contactenlijst. Ik tik op A7, ik tik op het pijltje eronder, en nu heeft-ie jou geselecteerd op de map."*
> * **`00:08`** — *"En zo zet ik hem ook weer uit. En nu ga ik een berichtje naar jou proberen te sturen."*
> * **`00:13`** — *"Kan dat? Maar we zitten toch in demogroep?"* — *"Ja, we zitten in de demogroep."* — *"Ik heb er eentje gestuurd."*
> * **`00:19`** — *"Oh ja, 'Kom naar het podium'! Stuur nog een keer, stuur nog een keer."*
> * **`00:24`** — *"Ja, 'Kom naar het'... of nee, 'Hoi van de app', toch?"* — *"Ja."* — *"Oké, top."*
> * **`00:30`** — *"Ik kan ook eigen bericht intypen."* — *"Nou, jij typt nu."*
> * **`00:35`** — *"Ze zijn niet aan elkaar verbonden trouwens met USB, voordat mensen denken dat we cheaten."*
> * **`00:42`** — *"Top."*
> * **`00:51`** — *"Je hebt denk ik wel echt zo'n pen nodig om te tikken..."* — *"Stylus."* — *"Ja, Nintendo-pen."* — *"Kijk, top."*

**Key frames (gesynchroniseerd met `fieldtest-elisa-2026-12-16.log`):**

| Tijd (video / klok) | Key frame | Wat er te zien is & koppeling met seriële log |
|---|---|---|
| `00:07` (`12:29:41`) | ![Contacten en 6m op kompas](media/IMG_3713_t07s.jpg) | Geselecteerde vriend op Kompas: onderaan haarscherp **`A7  A740   6m`** met GY-271 module naast het scherm. |
| `00:19` (`12:29:53`) | ![Inkomend bericht Kom naar het podium](media/IMG_3713_t19s.jpg) | Live inkomend LoRa-presetbericht bovenaan het scherm: **`A740: Kom naar het podium`**. Log (`12:29:51.208`): `DELIVERED 100000 -23 dBm` (**410 ms**). |
| `00:25` (`12:29:59`) | ![Inkomend bericht Hoi van de app](media/IMG_3713_t25s.jpg) | Tweede live LoRa-presetbericht op het scherm: **`A740: Hoi van de app`**. Log (`12:29:58.548`): `DELIVERED 100001 -22 dBm` (**410 ms**). |
| `00:31` (`12:30:05`) | ![On-screen QWERTY toetsenbord](media/IMG_3713_t31s.jpg) | Gebruiker typt eigen bericht (`Ff...` → `Ffftiup`) op het 1.8" resistieve QWERTY-toetsenbord. Log (`12:30:12.001`): `DELIVERED 100002 -23 dBm` (**410 ms**). |
| `00:37` (`12:30:11`) | ![Draadloos bewijs](media/IMG_3713_t37s.jpg) | Overzichtsshot dat aantoont dat de twee apparaten niet via USB met elkaar gekoppeld zijn (communicatie loopt volledig draadloos via LoRa). |

---

## 5. Bevindingen & Opgeloste Hardware-/Firmware-issues tijdens de Test

1. **`PEN` (GPIO 17) bleef hoog bij aanraking:**  
   Uit `TOUCH STAT` om `12:25:03` (`28.306 polls, reads 0, PEN now 1`) bleek dat het `PEN`-signaal van de ZJY180-modules bij aanraking niet omlaag trok, waardoor IRQ-gestuurde touch alle aanrakingen negeerde.  
   **Oplossing (`b35e350`):** `-D TOUCH_NO_IRQ` geactiveerd (SPI-drukpolling in ~241 µs/10 ms). Geverifieerd op live hardware (`94 reads/s`, `0 SPI bit errors`) en bewezen via 4/4 getypte en verzonden berichten.
2. **ESP32-S3 USB-hostdetectie & unsigned millisecond-underflow:**  
   Live test toonde aan dat `HWCDC::isPlugged()` op Arduino-ESP32 `false` teruggeeft zonder ESP-IDF's USJ-driver, en dat `now - (now | 1)` bij even milliseconden een unsigned underflow gaf in de USB- en 3.30 V battery-cutoff timers.  
   **Oplossing (`851acc3`, `16ef31a`):** Directe uitlezing van hardware-register `USB_SERIAL_JTAG.fram_num.sof_frame_index` met signed tijdsverschillen; geverifieerd stabiele `USB`-detectie in `ACTIVE` én `SLEEP`.
3. **Interne 0.96" TFT uitgeschakeld zonder verlies van `VEXT`-gating:**  
   In `69e5cc1` is het interne 0.96" display permanent in hardware-reset gezet (`PIN_BUILTIN_TFT_RST=LOW`, `BL=LOW`, `CS=HIGH`) terwijl `PIN_TFT_CS=26` behouden bleef, zodat `POWER_CAN_GATE_VEXT=1` blijft werken.
4. **Powerbank auto-shutoff aandachtspunt:**  
   In `ultra`-modus daalt de slaapstroom tot ~11–22 mA, waardoor standaard powerbanks automatisch kunnen afschakelen. Voor powerbank-tests is daarom `PWR MODE perf` of `balanced` gebruikt; voor de uiteindelijke 1S LiPo-batterij levert `ultra` de maximale gebruiksduur.

5. **Gebruikerservaring (UX) op 1.8" resistief toetsenbord (uit audio `IMG_3713`):**  
   Tijdens het intypen van eigen berichten merkten testers direct op dat een **stylus / pennetje** veel fijner tikt op het kleine 128×160 resistieve scherm dan een zachte vingertop (*"Je hebt denk ik wel echt zo'n pen nodig om te tikken — stylus / Nintendo-pen"*). Goede onderbouwing om voor een eindproduct óf een capacitief scherm / iets groter paneel te kiezen, óf primair op preset-berichten te leunen.

---

## 6. Energie-optimalisatie & 24-uurs Batterijdimensionering

Naast de veldtest zijn alle subsystemen geoptimaliseerd op branch `perf/power-optimization` (alle 4 PlatformIO-targets gecompileerd met 0 fouten):

* **ESP32-S3:** Clock scaling (`80 / 160 / 240 MHz`) + hardware Light Sleep op batterij (`DIO1` LoRa + `USER`-knop wakeup).
* **Bluetooth (NimBLE):** Alleen geïnitialiseerd tijdens het 2-minuten Setup-venster, daarna volledig `deinit(true)`.
* **Displays:** Extern 1.8" scherm met smooth PWM-dim + ST7735 `DISPOFF`/`SLPIN`; intern 0.96" scherm permanent in reset (`0 mA` extra).
* **UC6580 GNSS:** NMEA-trimming (`$CFGMSG`) + `VEXT` power-gating duty-cycling met SPI3 pin-parking in `ultra`-modus.
* **GY-271 Magnetometer (`QMC5883P`):** ODR verlaagd van 200 → 50 Hz; automatische hardware-standby (`~2–3 µA`) in slaap of buiten het Kompas-scherm.
* **Batterijtelemetrie (`VBAT`):** Onboard 390 kΩ / 100 kΩ spanningsdeler op GPIO 1 / GPIO 2 (`ADC_Ctrl`), LiPo-% curve op het scherm en 3.30 V diepontladingsbeveiliging.

| Modus | Gem. stroomverbruik (est.) | Benodigde energie (24 uur) | Aanbevolen 1S 3.7V LiPo (incl. ~20% marge) |
|---|---:|---:|---|
| **Baseline (vóór optimalisatie)** | ~120–140 mA | ~2.900–3.400 mAh | 3.500–4.000 mAh |
| **`balanced`** *(GPS continu, auto-sleep)* | ~60 mA | ~1.440 mAh | 1.800–2.000 mAh |
| **`ultra`** *(GNSS duty-cycled + Light Sleep)* | **~11–22 mA** | **~265–530 mAh** | **600–800 mAh** (24u+) / **1.000 mAh** (45u+) |

---

## 7. Commit-historie (`perf/power-optimization`)

```text
b35e350 fix(touch): re-enable TOUCH_NO_IRQ after live hardware showed PEN staying HIGH
26a2e00 feat(power): make perf mode permanently awake (no dim/sleep)
7add5d8 feat(radio): raise TX_DBM to 22 dBm for outdoor range testing
16ef31a fix(power): prevent uint32 underflow on even millis() in USB and VBAT cutoff timers
851acc3 fix(power): detect USB host via ESP32-S3 USB_SERIAL_JTAG SOF counter
69e5cc1 perf(display): keep internal 0.96" TFT in reset and off by default
faece4a fix(power): address verifier findings and fold post-baseline touchscreen polish
fbb79e4 perf(firmware): full subsystem power optimization for >=24h 1S LiPo runtime
901c249 (main) perf(firmware): overhaul XPT2046 touch driver, async DMA flush, and non-blocking LoRa task (#45)
```
