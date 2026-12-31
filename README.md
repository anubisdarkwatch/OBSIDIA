# OBSIDIA

> **Cyber-Hacker Pocket & Booth OS** — Blue Team Anti-Surveillance · Red Team Recon · DJ / Audio DSP · Dual-Mode LoRa Mesh (**Meshtastic + MeshCore**)

<p align="center"><a href="https://anubisdarkwatch.github.io/OBSIDIA/"><b>⚡ Flash it in your browser: anubisdarkwatch.github.io/OBSIDIA ⚡</b></a><br><sub>One click, no install: Chrome or Edge on desktop, USB cable, pick your board. The page also explains every mode.</sub></p>

OBSIDIA is a high-contrast Red & Black cyberpunk firmware and companion OS built around a **2-level Carousel UI**, custom **Chakra Petch** anti-aliased typography, sculpted **Nano Banana** 3D medallions, and a live 30/60 FPS **Egyptian Hieroglyph Matrix Rain** backdrop.

---

## Screens

<table>
<tr><td align="center"><img src="docs/screens/00_home_blue.png" width="280" alt="Home: Blue Team"><br><sub>Home: Blue Team</sub></td><td align="center"><img src="docs/screens/01_home_audio.png" width="280" alt="Home: DJ // Audio"><br><sub>Home: DJ // Audio</sub></td><td align="center"><img src="docs/screens/02_home_lora.png" width="280" alt="Home: LoRa Mesh"><br><sub>Home: LoRa Mesh</sub></td></tr>
<tr><td align="center"><img src="docs/screens/10_surveillance.png" width="280" alt="Surveillance: trackers, cameras + maker names"><br><sub>Surveillance: trackers, cameras + maker names</sub></td><td align="center"><img src="docs/screens/11_drone_rf.png" width="280" alt="Drone // RF: decoded Remote ID"><br><sub>Drone // RF: decoded Remote ID</sub></td><td align="center"><img src="docs/screens/14_signal_finder.png" width="280" alt="Signal Finder: warmer / colder"><br><sub>Signal Finder: warmer / colder</sub></td></tr>
<tr><td align="center"><img src="docs/screens/13_wifi_ids.png" width="280" alt="Wi-Fi IDS: fake AP + deauth watch"><br><sub>Wi-Fi IDS: fake AP + deauth watch</sub></td><td align="center"><img src="docs/screens/15_home_guard.png" width="280" alt="Home Guard: your own Wi-Fi"><br><sub>Home Guard: your own Wi-Fi</sub></td><td align="center"><img src="docs/screens/16_watch.png" width="280" alt="Watch Mode: missing device alert"><br><sub>Watch Mode: missing device alert</sub></td></tr>
<tr><td align="center"><img src="docs/screens/51_update.png" width="280" alt="SYSTEM: firmware update over Wi-Fi"><br><sub>SYSTEM: firmware update over Wi-Fi</sub></td><td align="center"><img src="docs/screens/52_update_progress.png" width="280" alt="Update download progress"><br><sub>Update download progress</sub></td><td></td></tr>
<tr><td align="center"><img src="docs/screens/21_security_check.png" width="280" alt="Security Check: graded A to F"><br><sub>Security Check: graded A to F</sub></td><td align="center"><img src="docs/screens/17_zigbee_scan.png" width="280" alt="Zigbee Scan: Zigbee + Thread networks (C5)"><br><sub>Zigbee Scan: Zigbee + Thread networks (C5)</sub></td><td align="center"><img src="docs/screens/20_wifi_recon.png" width="280" alt="Wi-Fi Recon: live AP scanner"><br><sub>Wi-Fi Recon: live AP scanner</sub></td></tr>
<tr><td align="center"><img src="docs/screens/30_track_id.png" width="280" alt="Track ID + WAV clip log"><br><sub>Track ID + WAV clip log</sub></td><td align="center"><img src="docs/screens/32_camelot.png" width="280" alt="Camelot keys + piano scales"><br><sub>Camelot keys + piano scales</sub></td><td align="center"><img src="docs/screens/33_soundcheck.png" width="280" alt="Soundcheck RTA + booth SPL"><br><sub>Soundcheck RTA + booth SPL</sub></td></tr>
<tr><td align="center"><img src="docs/screens/40_mesh_chat.png" width="280" alt="Mesh Chat: Meshtastic + MeshCore"><br><sub>Mesh Chat: Meshtastic + MeshCore</sub></td><td align="center"><img src="docs/screens/41_nodes.png" width="280" alt="LoRa nodes"><br><sub>LoRa nodes</sub></td><td align="center"><img src="docs/screens/50_system.png" width="280" alt="System settings"><br><sub>System settings</sub></td></tr>
<tr><td align="center"><img src="docs/screens/60_screensaver.png" width="280" alt="Screensaver"><br><sub>Screensaver: logo over glyph rain</sub></td><td></td><td></td></tr>
</table>

<sub>320×240 deck UI (T-Deck, CYD, NM-CYD-C5), rendered from the firmware's own drawing code with demo data. Regenerate with `python3 tools/screenshots/render.py`.</sub>

---

## Four Core Pillars

1. **Blue Team — Anti-Surveillance & Defense (`Cyan`)**
   - **BLE Surveillance Watch:** Passive detection of **Apple Find My / AirTags** (flags tags *away from their owner*), **Samsung SmartTags**, **Google Find Hub tags**, **Tile**, **Chipolo**, **Flipper Zero**, **Axon Bodycams** and **Meta Ray-Ban Smart Glasses**, with the **maker name** of every public address (IEEE OUI list built in).
   - **Surveillance cameras:** **Flock Safety** LPR cameras over Bluetooth *and* Wi-Fi (camera SSIDs, maker prefixes, the cameras' battery packs) plus **Raven** gunshot sensors; weaker signs show as `MAYBE CAM`.
   - **Drone Remote ID (ASTM F3411):** Full decode over Bluetooth and Wi-Fi beacons: serial, airborne / ground / **emergency**, altitude, height, speed, the operator's Self-ID text and the **pilot's distance and direction**.
   - **Signal Finder:** Press `OK` (or tap a row) on any tracker, camera, drone or AP to lock onto it and walk it down with a live dBm gauge: *GETTING WARMER / COLDER / RIGHT HERE*. Buttons there start **Watch Mode** or save the network as **home**.
   - **Wi-Fi IDS:** Evil Twin monitoring, a **Fake AP** watch (one radio answering to 3+ network names, e.g. a Pineapple) and a **Deauth Watch**: network, target device, channel, signal and reason code of each deauth, with *LIKELY ATTACK* at 10+ frames in 10 s.
   - **Home Guard:** Save your own network once; OBSIDIA warns when an unknown radio uses its name, its security gets weaker, or WPS is switched on. A change has to show up in two surveys in a row; *TRUST* silences one you made yourself.
   - **Watch Mode:** Pick any AP or Bluetooth device; it is checked every 30 s and raises an alert after 3 misses in a row, with last signal, last seen, checks, misses and AP channel changes.
   - **Zigbee Scan (T-Dongle-C5, NM-CYD-C5):** 802.15.4 channel energy plus the Zigbee and Thread networks heard: PAN ID, channel, signal and device count. Receive-only: it never joins or decrypts.
   - **Wi-Fi CSI Motion Tripwire:** Live room-reflection motion oscilloscope with Arm/Disarm.
2. **Red Team — Authorized Recon & Audit (`Crimson`)**
   - **Wi-Fi Recon:** Live AP scanner with channel, router maker, RSSI LED meters, and security grading (`OPEN`, `WEP`, `WPA2`, `WPA3`).
   - **Security Check:** Every network graded `A`–`F`, weakest first, with the reason (open, WEP, WPA only, WPA/WPA2 mixed, WPS PIN on, WPA3...).
   - **Probe OSINT:** Captures saved-network probe requests broadcast by nearby devices.
   - **Authorized Lab Beacon:** Benign `OBSIDIA-LAB` test beacon for verifying Blue Team sensors.
3. **DJ / Audio — Live Booth & Music (`Violet / Gold`)**
   - **Live BPM & Camelot Key Deck:** Real-time I2S / Far-Field mic DSP with sub-bass onset BPM, tap-tempo, 12-semitone Chromagram, and 24-key Camelot Wheel harmonic mix neighbors (`-1`, `+1`, `Relative`).
   - **Spectrum & Booth SPL:** Real-time frequency bars + booth redline warning.
   - **TrackID Setlist & Beat-Commander Mesh:** One-tap MicroSD setlist bookmarks + ESP-NOW wireless beat sync.
4. **LoRa Mesh — Off-Grid Dual-Mode (`Emerald`)**
   - **Meshtastic + MeshCore (`SX1262`):** Time-sliced **`BOTH`** mode or dedicated **`MESHTASTIC`** (US 915 LongFast `906.875 MHz`, SF11, BW250, AES-128-CTR) and **`MESHCORE`** (US `910.525 MHz`, SF7, BW62.5).
   - Decodes Meshtastic text + NodeInfo names (default-key LongFast) and MeshCore adverts + public-channel group text (AES-128 + HMAC verified), with duplicate suppression across relays.
   - Node list with names, hop count, RSSI/SNR and last-heard age; chat history with your own sent messages.
   - **T-Deck QWERTY** or web-deck chat TX on Meshtastic, MeshCore, or both (in `BOTH` mode a message goes out on each network).

---

## Supported Hardware

| Target | Chip | Display | Status |
| :--- | :--- | :--- | :--- |
| **LilyGo T-Deck / Plus** (`tdeck`) | ESP32-S3 | 320×240 ST7789 + GT911 Touch + QWERTY + Trackball + SX1262 LoRa + ES7210 Mic | **Flagship OBSIDIA v2.3** |
| **Amazon Echo Show 5 2nd Gen** (`echo-show-5/`) | MT8163 (Android) | 960×480 Widescreen + Far-Field Mic + BLE + Wi-Fi + T-Deck Bridge | **Android Kiosk Launcher** |
| **LilyGo T-Dongle-C5** (`tdongle-c5`) | ESP32-C5 | 160×80 ST7735S + 5 GHz + 802.15.4 + SD | Supported |
| **M5Stack StickS3** (`sticks3`) | ESP32-S3 | 240×135 ST7789 + M5PM1 + BMI270 Gyro + ES8311 Mic | Supported |
| **CYD 3.2" Cap** (`cyd-32`) & **2.8" CYD** (`cyd`, ILI9341 or two-USB ST7789 screen; on the two-USB board set SYSTEM > SCREEN COLORS to SWAP R/B; touch is calibrated on first boot, redo it from SYSTEM > TOUCH CALIBRATE) | ESP32 | 320×240 ST7789 / ILI9341 + Touch | Supported |
| **RockBase NM-CYD-C5 + NM-RF-HAT** (`nm-cyd-c5`) | ESP32-C5 | 320×240 ST7789 + 5 GHz + 802.15.4 + RF-HAT | Supported |
| **LilyGo T-Display P4** (`tdisplay-p4`) | ESP32-P4 + C6 | 4.1" AMOLED 568×1232 + SX1262 + ES8311 + GPS + IMU | Planned |

---

## Controls (320×240 deck boards)

| Input | Home / tool carousel | Inside a tool |
| :--- | :--- | :--- |
| Trackball left/right, swipe, `a`/`d` | Change pillar / tool | Adjust value (SYSTEM), set key (DJ deck) |
| Trackball up/down, vertical swipe, `w`/`s` | Down opens, up goes back | Scroll lists / move SYSTEM cursor; up at the top goes back |
| Trackball click, tap, `Enter` | Open | Primary action (arm CSI, bookmark, tap tempo, send…) |
| Trackball hold, `Esc`, top-left tap | Back | Back |
| `1`–`5` | Jump to pillar | — |

The **SYSTEM** pillar holds Web AP, brightness, LED aura, 180° rotation, CSI sensitivity and the RF demo simulator; settings persist in NVS.

## Web Command Deck

Turn on **WEB DECK AP** in SYSTEM (hold the button on compact boards). The board starts a **WPA2** access point:

- SSID `OBSIDIA`, password `obsidia-xxxx` (unique per device, shown on the SYSTEM screen)
- Open `http://192.168.4.1` (a captive-portal DNS redirects most phones automatically)

The deck shows threat score, audio engine, LoRa chat (send from the phone), LoRa nodes, the BLE watchlist and the Wi-Fi AP table, plus remote buttons and a phone-mic audio bridge. JSON is at `/api/state`; commands are `GET /api/cmd?…` and `GET /api/lora?t=<text>`; updates are `GET /api/update[?do=check|install]` and `POST /api/update` (`ssid`, `pass`).

## Over-the-Air Updates

From v2.4.0 the board can update itself over Wi-Fi from this repository's GitHub Pages site:

1. Turn on **WEB DECK AP**, open `http://192.168.4.1` and save your home Wi-Fi name and password in the **Firmware update** card. They are stored only on the device.
2. Tap **CHECK**, then **INSTALL UPDATE** (deck boards can also use **SYSTEM > FIRMWARE UPDATE**).
3. The board joins your Wi-Fi just long enough to download, writes the new version into its spare slot, and restarts. If the new version fails to start or crashes in its first 30 seconds, it goes back to the old one.

Boards flashed before v2.4.0 need **one last USB flash** from the web flasher to get the new two-slot layout. Settings and touch calibration are kept.

For maintainers: `build_all.sh` / `build_all.ps1` write `docs/firmware/scalewatch-<board>-app.bin` and `-app.json` next to the merged images. Devices only install a version that is newer than their own, so **bump `version.txt`** for every release you want to reach them, rebuild and push to `main`.

---

## Web Flasher (easiest)

Open **[anubisdarkwatch.github.io/OBSIDIA](https://anubisdarkwatch.github.io/OBSIDIA/)** in Chrome or Edge, plug the board in over USB, pick it from the list and press **Install**. Nothing to download or build. To build it yourself, use the steps below.

## Quick Build & Flash (ESP-IDF v6.1)

Windows (PowerShell):

```powershell
# Build for LilyGo T-Deck
.\build_all.ps1 -Boards tdeck

# Flash to COM port (e.g. COM15)
.\flash_board.ps1 -Board tdeck -Port COM15
```

Linux / macOS:

```bash
. $IDF_PATH/export.sh
./build_all.sh              # all boards -> docs/firmware/scalewatch-<board>-merged.bin (+ -app.bin / -app.json for OTA)
./build_all.sh tdeck        # one board
esptool.py --chip esp32s3 -p /dev/ttyACM0 write_flash 0x0 docs/firmware/scalewatch-tdeck-merged.bin
```

Host-side crypto self-test (AES-128 / SHA-256 / HMAC vectors used by the LoRa decoders):

```bash
cc -O2 -Imain tools/test_crypto.c main/obsidia_crypto.c -o test_crypto && ./test_crypto
```

GitHub Actions builds every board on each push and pull request and uploads the merged images as artifacts.

### Echo Show 5 (`cronos`) Companion App
See [`echo-show-5/`](echo-show-5/) for the 60 FPS `960×480` Android Home Launcher (`MainActivity.java`, `deploy_echo.ps1`, and browser-previewable `app/src/main/assets/www/index.html`).

---

*For authorized security research, defensive anti-surveillance awareness, off-grid LoRa experimentation, and live DJ performance.*

---

## Credits

- Tracker, Remote ID, camera-sign, fake-AP, maker-name, security-grade, deauth-detail, Home Guard, Watch Mode and Zigbee/Thread logic ported from [HexDeck](https://github.com/anubisdarkwatch/hexdeck).
- Flock / Raven detection signs from [flock-you](https://github.com/colonelpanichacks/flock-you) (MIT, © 2026 colonelpanichacks; thanks @NitekryDPaul and DeFlockJoplin). See [`docs/credits.txt`](docs/credits.txt).
- Maker names from the IEEE OUI registry via the [`oui-data`](https://www.npmjs.com/package/oui-data) package; regenerate with `python3 tools/makers.py`.
