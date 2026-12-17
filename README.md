# OBSIDIA

> **Cyber-Hacker Pocket & Booth OS** — Blue Team Anti-Surveillance · Red Team Recon · DJ / Audio DSP · Dual-Mode LoRa Mesh (**Meshtastic + MeshCore**)

OBSIDIA is a high-contrast Red & Black cyberpunk firmware and companion OS built around a **2-level Carousel UI**, custom **Chakra Petch** anti-aliased typography, sculpted **Nano Banana** 3D medallions, and a live 30/60 FPS **Egyptian Hieroglyph Matrix Rain** backdrop.

---

## Four Core Pillars

1. **Blue Team — Anti-Surveillance & Defense (`Cyan`)**
   - **BLE Surveillance Watch:** Passive detection of **Apple AirTags**, **Flock Safety LPR cameras**, **Axon Bodycams**, **Meta Ray-Ban Smart Glasses**, **Samsung SmartTags**, **Tile**, **Flipper Zero**, and **FAA Drone Remote ID**.
   - **Wi-Fi IDS:** Real-time Deauth/Disassoc flood & Evil Twin anomaly monitoring + 2.4 GHz channel spectrum.
   - **Wi-Fi CSI Motion Tripwire:** Live room-reflection motion oscilloscope with Arm/Disarm.
2. **Red Team — Authorized Recon & Audit (`Crimson`)**
   - **Wi-Fi Recon:** Live AP scanner with channel, MAC/BSSID, RSSI LED meters, and security grading (`OPEN`, `WEP`, `WPA2`, `WPA3`).
   - **Probe OSINT:** Captures saved-network probe requests broadcast by nearby devices.
   - **Authorized Lab Beacon:** Benign `OBSIDIA-LAB` test beacon for verifying Blue Team sensors.
3. **DJ / Audio — Live Booth & Music (`Violet / Gold`)**
   - **Live BPM & Camelot Key Deck:** Real-time I2S / Far-Field mic DSP with sub-bass onset BPM, tap-tempo, 12-semitone Chromagram, and 24-key Camelot Wheel harmonic mix neighbors (`-1`, `+1`, `Relative`).
   - **Spectrum & Booth SPL:** Real-time frequency bars + booth redline warning.
   - **TrackID Setlist & Beat-Commander Mesh:** One-tap MicroSD setlist bookmarks + ESP-NOW wireless beat sync.
4. **LoRa Mesh — Off-Grid Dual-Mode (`Emerald`)**
   - **Meshtastic + MeshCore (`SX1262`):** Time-sliced **`BOTH`** mode or dedicated **`MESHTASTIC`** (US 915 LongFast `906.875 MHz`, SF11, BW250, AES-128-CTR) and **`MESHCORE`** (US `910.525 MHz`, SF7, BW62.5).
   - Live node discovery, RSSI/SNR, 915 MHz noise floor, and direct **T-Deck QWERTY** public chat TX.

---

## Supported Hardware

| Target | Chip | Display | Status |
| :--- | :--- | :--- | :--- |
| **LilyGo T-Deck / Plus** (`tdeck`) | ESP32-S3 | 320×240 ST7789 + GT911 Touch + QWERTY + Trackball + SX1262 LoRa + ES7210 Mic | **Flagship OBSIDIA v2.2** |
| **Amazon Echo Show 5 2nd Gen** (`echo-show-5/`) | MT8163 (Android) | 960×480 Widescreen + Far-Field Mic + BLE + Wi-Fi + T-Deck Bridge | **Android Kiosk Launcher** |
| **LilyGo T-Dongle-C5** (`tdongle-c5`) | ESP32-C5 | 160×80 ST7735S + 5 GHz + 802.15.4 + SD | Supported |
| **M5Stack StickS3** (`sticks3`) | ESP32-S3 | 240×135 ST7789 + M5PM1 + BMI270 Gyro + ES8311 Mic | Supported |
| **CYD 3.2" Cap** (`cyd-32`) & **2.8" CYD** (`cyd`) | ESP32 | 320×240 ST7789 / ILI9341 + Touch | Supported |
| **RockBase NM-CYD-C5 + NM-RF-HAT** (`nm-cyd-c5`) | ESP32-C5 | 320×240 ST7789 + 5 GHz + 802.15.4 + RF-HAT | Supported |
| **LilyGo T-Display P4** (`tdisplay-p4`) | ESP32-P4 + C6 | 4.1" AMOLED 568×1232 + SX1262 + ES8311 + GPS + IMU | Planned |

---

## Quick Build & Flash (ESP-IDF v6.1)

```powershell
# Build for LilyGo T-Deck
.\build_all.ps1 -Boards tdeck

# Flash to COM port (e.g. COM15)
.\flash_board.ps1 -Board tdeck -Port COM15
```

### Echo Show 5 (`cronos`) Companion App
See [`echo-show-5/`](echo-show-5/) for the 60 FPS `960×480` Android Home Launcher (`MainActivity.java`, `deploy_echo.ps1`, and browser-previewable `app/src/main/assets/www/index.html`).

---

*For authorized security research, defensive anti-surveillance awareness, off-grid LoRa experimentation, and live DJ performance.*
