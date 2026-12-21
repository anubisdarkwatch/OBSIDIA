/*
 * OBSIDIA v2.2 — M5Stack Tab5 Edition (1280x720 HD IPS + ESP32-P4 + ESP32-C6)
 * Full-Res Nano Banana Anubis Artwork, 30 FPS Egyptian Hieroglyph Matrix Rain,
 * Sharp Red & Black Cyber-Hacker Carousel, Native Wi-Fi 6 Recon, and Standalone
 * M5.Mic DJ // AUDIO Studio Suite (TrackID, BPM + CDJ Pitch %, Giant Glowing
 * 12-Key Piano Scales, Soundcheck Low/Mid/High RTA & Booth dB SPL).
 */
#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <math.h>
#include "obsidia_art.h"

static constexpr int W = 1280;
static constexpr int H = 720;

/* Signature OBSIDIA Red & Black + Pillar Neon Palette */
static constexpr uint32_t C_BG       = 0x000000;
static constexpr uint32_t C_SURF     = 0x0C0509;
static constexpr uint32_t C_SURF2    = 0x18080F;
static constexpr uint32_t C_INSET    = 0x030204;
static constexpr uint32_t C_BDR      = 0x601422;
static constexpr uint32_t C_BDR_DIM  = 0x300E16;
static constexpr uint32_t C_TEXT     = 0xFFFFFF;
static constexpr uint32_t C_MUTED    = 0xC8D4E8;
static constexpr uint32_t C_DIM      = 0x5C2A36;

static constexpr uint32_t C_CRIMSON  = 0xFF143C;
static constexpr uint32_t C_RED_GLOW = 0xFF4868;
static constexpr uint32_t C_GOLD     = 0xF5BC42;
static constexpr uint32_t C_CYAN     = 0x00F0FF;
static constexpr uint32_t C_VIOLET   = 0xD048FF;
static constexpr uint32_t C_EMERALD  = 0x10F088;
static constexpr uint32_t C_AMBER    = 0xFFA800;

static M5Canvas canvas(&M5.Display);

/* =========================================================================
 * 16 CUSTOM EGYPTIAN HIEROGLYPHS FOR MATRIX RAIN
 * ========================================================================= */
static const uint8_t HIEROGLYPHS[16][9] = {
    { 0x1C, 0x22, 0x22, 0x1C, 0x08, 0x3E, 0x08, 0x08, 0x08 }, // Ankh
    { 0x00, 0x3E, 0x41, 0x5D, 0x49, 0x3E, 0x14, 0x22, 0x01 }, // Eye of Horus
    { 0x3E, 0x08, 0x3E, 0x08, 0x3E, 0x1C, 0x1C, 0x3E, 0x7F }, // Djed
    { 0x08, 0x00, 0x08, 0x1C, 0x1C, 0x3E, 0x3E, 0x7F, 0x7F }, // Pyramid
    { 0x22, 0x1C, 0x3E, 0x7F, 0x3E, 0x7F, 0x3E, 0x1C, 0x22 }, // Scarab
    { 0x00, 0x2A, 0x55, 0x00, 0x2A, 0x55, 0x00, 0x2A, 0x55 }, // Water
    { 0x0C, 0x1E, 0x1E, 0x1C, 0x1C, 0x0C, 0x08, 0x08, 0x1C }, // Feather
    { 0x00, 0x1C, 0x22, 0x49, 0x49, 0x49, 0x22, 0x1C, 0x00 }, // Sun
    { 0x08, 0x08, 0x49, 0x2A, 0x1C, 0x2A, 0x49, 0x08, 0x08 }, // Star
    { 0x30, 0x58, 0x08, 0x08, 0x08, 0x08, 0x08, 0x14, 0x22 }, // Was Scepter
    { 0x00, 0x1C, 0x22, 0x41, 0x41, 0x22, 0x1C, 0x7F, 0x00 }, // Shen
    { 0x0C, 0x1C, 0x1E, 0x1E, 0x1C, 0x18, 0x18, 0x18, 0x18 }, // Reed
    { 0x1C, 0x22, 0x20, 0x10, 0x08, 0x08, 0x08, 0x08, 0x08 }, // Crook
    { 0x00, 0x08, 0x1C, 0x08, 0x00, 0x63, 0x77, 0x7F, 0x7F }, // Horizon
    { 0x28, 0x28, 0x3C, 0x3E, 0x1C, 0x1C, 0x18, 0x18, 0x38 }, // Jackal
    { 0x1C, 0x2A, 0x3E, 0x1C, 0x08, 0x10, 0x1E, 0x02, 0x3E }, // Uraeus
};

/* =========================================================================
 * CAMELOT WHEEL & 6 PRODUCER MUSICAL SCALES
 * ========================================================================= */
static const char *CAM_CODE[24] = {
    "1A","2A","3A","4A","5A","6A","7A","8A","9A","10A","11A","12A",
    "1B","2B","3B","4B","5B","6B","7B","8B","9B","10B","11B","12B"
};
static const char *KEY_NAME[24] = {
    "G#m","D#m","A#m","Fm","Cm","Gm","Dm","Am","Em","Bm","F#m","C#m",
    "B","F#","Db","Ab","Eb","Bb","F","C","G","D","A","E"
};
static const uint8_t CAM_ROOT[24] = {
    8,3,10,5,0,7,2,9,4,11,6,1, 11,6,1,8,3,10,5,0,7,2,9,4
};
static const float KS_MAJ[12] = { 6.35f,2.23f,3.48f,2.33f,4.38f,4.09f,2.52f,5.19f,2.39f,3.66f,2.29f,2.88f };
static const float KS_MIN[12] = { 6.33f,2.68f,3.52f,5.38f,2.60f,3.53f,2.54f,4.75f,3.98f,2.69f,3.34f,3.17f };
static const uint16_t SCALE_MASKS[6] = { 0x05AD, 0x0AB5, 0x09AD, 0x06AD, 0x05AB, 0x04A9 };
static const char *SCALE_NAMES[6] = { "NAT MINOR", "MAJOR", "HARM MINOR", "DORIAN", "PHRYGIAN", "PENTATONIC" };

/* =========================================================================
 * APP STATE
 * ========================================================================= */
enum Pillar { PIL_BLUE = 0, PIL_RED, PIL_AUDIO, PIL_LORA, PIL_SYS, PIL_COUNT };

struct WifiAp {
    char ssid[34];
    char bssid[20];
    int  ch;
    int  rssi;
    char auth[8];
};

struct TrackTag {
    uint32_t ts_sec;
    float    bpm;
    uint8_t  cam;
    char     label[32];
};

static bool     s_in_tool   = false;
static int      s_pil       = PIL_BLUE;
static int      s_tab       = 0;
static int      s_rain_mode = 1;  // 0=OFF, 1=SUBTLE, 2=HIGH
static int      s_bright    = 90;
static int      s_lora_mode = 0;  // 0=BOTH, 1=MT, 2=MC
static uint32_t s_toast_ms  = 0;
static char     s_toast[48] = {0};

/* Live Wi-Fi Recon Table (ESP32-C6) */
static WifiAp   s_aps[20];
static int      s_ap_cnt     = 0;
static int      s_ap_open    = 0;
static bool     s_wifi_ready = false;
static uint32_t s_last_scan  = 0;

/* Live Audio DSP State (M5.Mic) */
static float    s_bpm        = 128.0f;
static int      s_tgt_bpm    = 128;
static uint8_t  s_cam_idx    = 7;   // 8A Am
static uint8_t  s_scale_mode = 0;
static uint8_t  s_spl_db     = 64;
static uint8_t  s_peak_db    = 64;
static uint8_t  s_low_pct    = 40, s_mid_pct = 35, s_high_pct = 28;
static uint8_t  s_eq[12]     = {0};
static uint8_t  s_chroma[12] = {0};
static bool     s_beat_hit   = false;
static bool     s_mic_ok     = false;
static uint32_t s_last_tap   = 0;
static TrackTag s_tags[8];
static int      s_tag_cnt    = 0;

static void showToast(const char *msg)
{
    snprintf(s_toast, sizeof(s_toast), "%s", msg);
    s_toast_ms = millis() + 1800;
}

static uint16_t scaleMask(uint8_t root, uint8_t mode)
{
    uint16_t rel = SCALE_MASKS[mode % 6];
    uint16_t out = 0;
    for (int i = 0; i < 12; i++) if (rel & (1U << i)) out |= (1U << ((i + root) % 12));
    return out;
}

static uint32_t pillarAccent(int p)
{
    switch (p) {
        case PIL_BLUE:  return C_CYAN;
        case PIL_RED:   return C_CRIMSON;
        case PIL_AUDIO: return C_VIOLET;
        case PIL_LORA:  return C_EMERALD;
        default:        return C_CRIMSON;
    }
}

static const char *pillarTitle(int p)
{
    switch (p) {
        case PIL_BLUE:  return "BLUE TEAM";
        case PIL_RED:   return "RED TEAM";
        case PIL_AUDIO: return "DJ // AUDIO";
        case PIL_LORA:  return "LORA MESH";
        default:        return "SYSTEM";
    }
}

/* =========================================================================
 * AUDIO DSP (GOERTZEL 12-BAND RTA + BPM + CAMELOT KEY ON M5.MIC)
 * ========================================================================= */
static float goertzel(const float *x, int N, float hz)
{
    float w = 2.0f * (float)M_PI * hz / 16000.0f;
    float coeff = 2.0f * cosf(w);
    float s0 = 0, s1 = 0, s2 = 0;
    for (int i = 0; i < N; i++) {
        s0 = x[i] + coeff * s1 - s2;
        s2 = s1; s1 = s0;
    }
    float p = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return (p > 0.0f) ? sqrtf(p) / (float)N : 0.0f;
}

static void pollAudioDsp()
{
    static int16_t pcm[256];
    static float   xf[256];
    static float   chroma_ema[12] = {0};
    static float   bass_ema = 12.0f;
    static float   peak_f = 62.0f;
    static uint32_t last_onset = 0;
    static uint32_t frame = 0;
    static const float EQ_HZ[12] = { 65,110,175,260,400,620,950,1450,2200,3300,4800,6800 };
    static const float NOTE_HZ[12] = { 130.81f,138.59f,146.83f,155.56f,164.81f,174.61f,
                                       185.00f,196.00f,207.65f,220.00f,233.08f,246.94f };

    frame++;
    if (s_mic_ok && M5.Mic.record(pcm, 256, 16000, false)) {
        float rms_acc = 0;
        for (int i = 0; i < 256; i++) {
            float v = (float)pcm[i] / 32768.0f;
            xf[i] = v;
            rms_acc += v * v;
        }
        float rms = sqrtf(rms_acc / 256.0f);
        float db = (rms > 0.0005f) ? (108.0f + 20.0f * log10f(rms)) : 50.0f;
        if (db < 50.0f) db = 50.0f;
        if (db > 114.0f) db = 114.0f;
        if (db > peak_f) peak_f = db; else peak_f = peak_f * 0.985f + db * 0.015f;
        s_spl_db  = (uint8_t)db;
        s_peak_db = (uint8_t)peak_f;

        float bass = 0;
        int ls = 0, ms = 0, hs = 0;
        for (int b = 0; b < 12; b++) {
            float m = goertzel(xf, 256, EQ_HZ[b]) * 680.0f;
            if (b < 2) bass += m;
            if (m > 100.0f) m = 100.0f;
            s_eq[b] = (uint8_t)m;
            if (b < 4) ls += s_eq[b];
            else if (b < 8) ms += s_eq[b];
            else hs += s_eq[b];
        }
        s_low_pct  = (uint8_t)(ls / 4);
        s_mid_pct  = (uint8_t)(ms / 4);
        s_high_pct = (uint8_t)(hs / 4);

        uint32_t now = millis();
        bool onset = (bass > bass_ema * 1.55f && bass > 15.0f && (now - last_onset) > 310);
        bass_ema = bass_ema * 0.90f + bass * 0.10f;
        s_beat_hit = onset;
        if (onset) {
            uint32_t ibi = now - last_onset;
            last_onset = now;
            if (ibi >= 330 && ibi <= 850) {
                float inst = 60000.0f / (float)ibi;
                while (inst < 80.0f) inst *= 2.0f;
                while (inst > 170.0f) inst *= 0.5f;
                s_bpm = s_bpm * 0.84f + inst * 0.16f;
            }
        }

        if ((frame % 3) == 0 && rms > 0.006f) {
            for (int n = 0; n < 12; n++) {
                float c = goertzel(xf, 256, NOTE_HZ[n]) + goertzel(xf, 256, NOTE_HZ[n] * 2.0f) * 0.8f;
                chroma_ema[n] = chroma_ema[n] * 0.86f + c * 0.14f;
                float scaled = chroma_ema[n] * 950.0f;
                s_chroma[n] = (uint8_t)(scaled > 100.0f ? 100.0f : scaled);
            }
            if ((frame % 9) == 0) {
                float best = -1e9f; uint8_t bi = s_cam_idx;
                for (int k = 0; k < 24; k++) {
                    const float *t = (k < 12) ? KS_MIN : KS_MAJ;
                    float d = 0;
                    for (int p = 0; p < 12; p++) d += chroma_ema[(p + CAM_ROOT[k]) % 12] * t[p];
                    if (d > best) { best = d; bi = (uint8_t)k; }
                }
                s_cam_idx = bi;
            }
        }
    }
}

/* =========================================================================
 * NATIVE ESP32-C6 WI-FI 6 RECON SCANNER
 * ========================================================================= */
static void pollWifiRecon()
{
    if (!s_wifi_ready) return;
    int n = WiFi.scanComplete();
    if (n >= 0) {
        s_ap_cnt = 0;
        s_ap_open = 0;
        for (int i = 0; i < n && s_ap_cnt < 20; i++) {
            String ss = WiFi.SSID(i);
            if (ss.length() == 0) continue;
            WifiAp &a = s_aps[s_ap_cnt++];
            snprintf(a.ssid, sizeof(a.ssid), "%s", ss.c_str());
            snprintf(a.bssid, sizeof(a.bssid), "%s", WiFi.BSSIDstr(i).c_str());
            a.ch   = WiFi.channel(i);
            a.rssi = WiFi.RSSI(i);
            wifi_auth_mode_t am = WiFi.encryptionType(i);
            if (am == WIFI_AUTH_OPEN) { strcpy(a.auth, "OPEN"); s_ap_open++; }
            else if (am == WIFI_AUTH_WEP) { strcpy(a.auth, "WEP"); s_ap_open++; }
            else if (am == WIFI_AUTH_WPA3_PSK || am == WIFI_AUTH_WPA2_WPA3_PSK) strcpy(a.auth, "WPA3");
            else strcpy(a.auth, "WPA2");
        }
        WiFi.scanDelete();
        s_last_scan = millis();
    } else if (n == WIFI_SCAN_FAILED && millis() - s_last_scan > 8000) {
        WiFi.scanNetworks(true, true);
        s_last_scan = millis();
    }
}

/* =========================================================================
 * DRAWING HELPERS (1280x720 SHARP CYBER-HACKER HUD + HIEROGLYPH RAIN)
 * ========================================================================= */
static void drawGlyph(int x, int y, uint8_t idx, uint32_t col)
{
    const uint8_t *g = HIEROGLYPHS[idx & 15];
    for (int r = 0; r < 9; r++) {
        uint8_t row = g[r];
        if (!row) continue;
        for (int c = 0; c < 7; c++) {
            if (row & (1 << (6 - c))) canvas.fillRect(x + c * 2, y + r * 2, 2, 2, col);
        }
    }
}

static void drawHieroglyphRain(uint32_t now_ms, uint32_t acc)
{
    if (s_rain_mode == 0) return;
    const int cols = 42;
    const int cellH = 26;
    const int rowsTot = 34;
    bool hi = (s_rain_mode == 2);
    uint32_t cHead = hi ? 0xFF4868 : 0x99182E;
    uint32_t cMid  = hi ? 0xB80E2E : 0x5A0816;
    uint32_t cTail = hi ? 0x4A0614 : 0x26030A;

    for (int c = 0; c < cols; c++) {
        uint32_t seed = (uint32_t)(c * 2654435761UL) ^ 0xA51B3C7DU;
        uint32_t spd = 95 + (seed % 120);
        int head = (int)(((now_ms / spd) + ((seed >> 8) % rowsTot)) % rowsTot);
        int tlen = 5 + (int)((seed >> 16) % 5);
        int x = 10 + c * 30;
        for (int t = 0; t < tlen; t++) {
            int rr = head - t;
            if (rr < 0 || rr > 28) continue;
            uint8_t gi = (uint8_t)(((seed >> 4) + rr * 7 + (t == 0 ? (now_ms / 220) : 0)) & 15);
            uint32_t col = (t == 0) ? ((c % 6 == 0) ? acc : cHead) : (t == 1 ? cMid : cTail);
            drawGlyph(x, 6 + rr * cellH, gi, col);
        }
    }
}

static void drawCyberCard(int x, int y, int w, int h, uint32_t fill, uint32_t bdr, uint32_t brk, int r = 16)
{
    canvas.fillRoundRect(x, y, w, h, r, fill);
    canvas.drawRoundRect(x, y, w, h, r, bdr);
    canvas.drawRoundRect(x + 1, y + 1, w - 2, h - 2, r - 1, bdr);
    /* Glowing top accent bar */
    canvas.fillRoundRect(x + 28, y, w - 56, 4, 2, brk);
}

static void drawLedBar(int x, int y, int w, int h, int pct, uint32_t col)
{
    int segs = 10;
    int sw = (w - (segs - 1) * 4) / segs;
    int lit = (pct * segs + 50) / 100;
    for (int i = 0; i < segs; i++) {
        canvas.fillRoundRect(x + i * (sw + 4), y, sw, h, 3, (i < lit) ? col : C_BDR_DIM);
    }
}

static void drawTopBar(const char *title, bool back, uint32_t acc)
{
    canvas.fillRect(0, 0, W, 68, C_BG);
    canvas.fillRect(0, 66, W, 2, C_CRIMSON);

    if (back) {
        canvas.fillRoundRect(18, 12, 146, 44, 22, C_SURF2);
        canvas.drawRoundRect(18, 12, 146, 44, 22, C_CRIMSON);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_TEXT);
        canvas.drawString("< BACK", 91, 34);

        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(acc);
        canvas.drawString(title, 186, 35);
    } else {
        canvas.drawJpg(anubis_seal_jpg, anubis_seal_jpg_len, 18, 8, 52, 52, 0, 0, 52.0f / 180.0f, 52.0f / 180.0f);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(C_CRIMSON);
        canvas.drawString("OBSIDIA", 84, 36);
        canvas.setTextColor(C_TEXT);
        canvas.drawString("OBSIDIA", 82, 34);
        canvas.setFont(&fonts::FreeSansBold9pt7b);
        canvas.setTextColor(C_GOLD);
        canvas.drawString("TAB5 // HD", 268, 35);
    }

    /* Right status pills: Wi-Fi, Mic, Battery */
    int bat = M5.Power.getBatteryLevel();
    char bbuf[16];
    snprintf(bbuf, sizeof(bbuf), "BAT %d%%", bat);
    canvas.setFont(&fonts::FreeSansBold9pt7b);
    canvas.setTextDatum(middle_center);

    canvas.fillRoundRect(W - 134, 16, 114, 34, 17, C_SURF2);
    canvas.drawRoundRect(W - 134, 16, 114, 34, 17, (bat < 20) ? C_CRIMSON : C_EMERALD);
    canvas.setTextColor((bat < 20) ? C_CRIMSON : C_EMERALD);
    canvas.drawString(bbuf, W - 77, 33);

    canvas.fillRoundRect(W - 242, 16, 98, 34, 17, C_SURF2);
    canvas.drawRoundRect(W - 242, 16, 98, 34, 17, s_mic_ok ? C_VIOLET : C_DIM);
    canvas.setTextColor(s_mic_ok ? C_VIOLET : C_DIM);
    canvas.drawString(s_mic_ok ? "MIC OK" : "NO MIC", W - 193, 33);

    canvas.fillRoundRect(W - 350, 16, 98, 34, 17, C_SURF2);
    canvas.drawRoundRect(W - 350, 16, 98, 34, 17, s_wifi_ready ? C_CYAN : C_DIM);
    canvas.setTextColor(s_wifi_ready ? C_CYAN : C_DIM);
    canvas.drawString("WIFI-6", W - 301, 33);
}

/* =========================================================================
 * HOME CAROUSEL (1280x720)
 * ========================================================================= */
static void drawHome()
{
    uint32_t acc = pillarAccent(s_pil);
    drawTopBar("OBSIDIA", false, C_CRIMSON);

    /* Side peek touch rails */
    canvas.fillRoundRect(16, 170, 68, 380, 24, C_SURF2);
    canvas.drawRoundRect(16, 170, 68, 380, 24, C_BDR);
    canvas.fillRoundRect(W - 84, 170, 68, 380, 24, C_SURF2);
    canvas.drawRoundRect(W - 84, 170, 68, 380, 24, C_BDR);
    canvas.setFont(&fonts::FreeSansBold24pt7b);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(C_CRIMSON);
    canvas.drawString("<", 50, 360);
    canvas.drawString(">", W - 50, 360);

    /* Main Hero Card */
    int cx = 110, cy = 104, cw = W - 220, ch = 540;
    drawCyberCard(cx, cy, cw, ch, C_SURF, acc, acc, 28);

    const uint8_t *jpg = icon_blue_jpg; size_t jlen = icon_blue_jpg_len;
    const char *sub = "ANTI-SURVEILLANCE // DEFENSE";
    const char *cta = "OPEN BLUE TEAM";
    char v0[16] = "0", v1[16] = "0", v2[16] = "LIVE";
    char l0[16] = "ALERTS", l1[16] = "APs", l2[16] = "STATUS";
    uint32_t c0 = C_CRIMSON, c1 = C_CYAN, c2 = C_EMERALD;

    if (s_pil == PIL_BLUE) {
        jpg = icon_blue_jpg; jlen = icon_blue_jpg_len;
        sub = "ANTI-SURVEILLANCE // DEFENSE"; cta = "OPEN BLUE TEAM";
        snprintf(v0, sizeof(v0), "%d", s_ap_open);
        snprintf(v1, sizeof(v1), "%d", s_ap_cnt);
        snprintf(v2, sizeof(v2), "ARMED");
        strcpy(l0, "OPEN APs"); strcpy(l1, "SCANNING"); strcpy(l2, "WATCH");
    } else if (s_pil == PIL_RED) {
        jpg = icon_red_jpg; jlen = icon_red_jpg_len;
        sub = "WI-FI 6 RECON // SECURITY AUDIT"; cta = "OPEN RED TEAM";
        snprintf(v0, sizeof(v0), "%d", s_ap_cnt);
        snprintf(v1, sizeof(v1), "%d", s_ap_open);
        snprintf(v2, sizeof(v2), "WIFI-6");
        strcpy(l0, "NETWORKS"); strcpy(l1, "OPEN/WEP"); strcpy(l2, "RADIO");
        c0 = C_TEXT; c1 = C_AMBER; c2 = C_CRIMSON;
    } else if (s_pil == PIL_AUDIO) {
        jpg = icon_music_jpg; jlen = icon_music_jpg_len;
        sub = "TRACK ID // BPM & PITCH // PIANO SCALES // RTA"; cta = "OPEN DJ // AUDIO STUDIO";
        snprintf(v0, sizeof(v0), "%.1f", s_bpm);
        snprintf(v1, sizeof(v1), "%s %s", CAM_CODE[s_cam_idx], KEY_NAME[s_cam_idx]);
        snprintf(v2, sizeof(v2), "%u dB", s_spl_db);
        strcpy(l0, "LIVE BPM"); strcpy(l1, "KEY"); strcpy(l2, "BOOTH SPL");
        c0 = C_GOLD; c1 = C_VIOLET; c2 = (s_spl_db >= 98) ? C_CRIMSON : C_EMERALD;
    } else if (s_pil == PIL_LORA) {
        jpg = icon_lora_jpg; jlen = icon_lora_jpg_len;
        sub = "MESHTASTIC // MESHCORE DUAL BRIDGE"; cta = "OPEN LORA MESH";
        snprintf(v0, sizeof(v0), "%s", s_lora_mode == 0 ? "BOTH" : s_lora_mode == 1 ? "MT" : "MC");
        snprintf(v1, sizeof(v1), "915");
        snprintf(v2, sizeof(v2), "BRIDGE");
        strcpy(l0, "MODE"); strcpy(l1, "MHZ US"); strcpy(l2, "T-DECK");
        c0 = C_EMERALD; c1 = C_TEXT; c2 = C_GOLD;
    } else {
        jpg = anubis_seal_jpg; jlen = anubis_seal_jpg_len;
        sub = "ANUBIS DARKWATCH // TAB5 CONTROL"; cta = "OPEN SYSTEM";
        snprintf(v0, sizeof(v0), "%d%%", M5.Power.getBatteryLevel());
        snprintf(v1, sizeof(v1), "%d%%", s_bright);
        snprintf(v2, sizeof(v2), "%s", s_rain_mode == 0 ? "OFF" : s_rain_mode == 1 ? "SUBTLE" : "HIGH");
        strcpy(l0, "BATTERY"); strcpy(l1, "BRIGHT"); strcpy(l2, "GLYPHS");
        c0 = C_EMERALD; c1 = C_GOLD; c2 = C_CRIMSON;
    }

    /* Sculpted 200x200 Nano Banana Medallion */
    canvas.fillRoundRect(cx + 38, cy + 40, 212, 212, 26, C_INSET);
    canvas.drawRoundRect(cx + 38, cy + 40, 212, 212, 26, acc);
    if (s_pil == PIL_SYS) {
        canvas.drawJpg(jpg, jlen, cx + 54, cy + 56);
    } else {
        canvas.drawJpg(jpg, jlen, cx + 44, cy + 46);
    }

    /* Title & Subtitle */
    canvas.setFont(&fonts::FreeSansBold24pt7b);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(acc);
    canvas.drawString(pillarTitle(s_pil), cx + 286, cy + 94);
    canvas.setTextColor(C_TEXT);
    canvas.drawString(pillarTitle(s_pil), cx + 284, cy + 92);

    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextColor(C_MUTED);
    canvas.drawString(sub, cx + 286, cy + 148);
    canvas.fillRect(cx + 286, cy + 178, cw - 330, 2, C_BDR);

    /* 3 Pure-Black Live Telemetry Boxes */
    int py = cy + 206, ph = 152, pw = (cw - 360) / 3;
    const char *vs[3] = { v0, v1, v2 };
    const char *ls[3] = { l0, l1, l2 };
    uint32_t    cs[3] = { c0, c1, c2 };
    for (int i = 0; i < 3; i++) {
        int px = cx + 286 + i * (pw + 18);
        canvas.fillRoundRect(px, py, pw, ph, 18, C_INSET);
        canvas.drawRoundRect(px, py, pw, ph, 18, C_BDR);
        canvas.fillRoundRect(px + 20, py, pw - 40, 4, 2, cs[i]);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(cs[i]);
        canvas.drawString(vs[i], px + pw / 2, py + 62);
        canvas.setFont(&fonts::FreeSansBold9pt7b);
        canvas.setTextColor(C_MUTED);
        canvas.drawString(ls[i], px + pw / 2, py + 116);
    }

    /* Full-Pill Vivid Neon CTA */
    canvas.fillRoundRect(cx + 42, cy + ch - 96, cw - 84, 68, 34, acc);
    canvas.setFont(&fonts::FreeSansBold18pt7b);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(C_BG);
    canvas.drawString(cta, W / 2, cy + ch - 62);

    /* Bottom Page Indicator Dots */
    int sx = W / 2 - (PIL_COUNT - 1) * 28;
    for (int i = 0; i < PIL_COUNT; i++) {
        int dx = sx + i * 56;
        if (i == s_pil) canvas.fillRoundRect(dx - 22, H - 34, 44, 10, 5, acc);
        else canvas.fillCircle(dx, H - 29, 6, C_DIM);
    }
}

/* =========================================================================
 * ACTIVE TOOL WORKSPACES (1280x720 HD)
 * ========================================================================= */
static void drawSubTabs(const char *tabs[], int n, uint32_t acc)
{
    int x = 24;
    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextDatum(middle_center);
    for (int i = 0; i < n; i++) {
        int tw = 240;
        bool on = (s_tab == i);
        canvas.fillRoundRect(x, 82, tw, 46, 23, on ? acc : C_SURF2);
        canvas.drawRoundRect(x, 82, tw, 46, 23, on ? acc : C_BDR);
        canvas.setTextColor(on ? C_BG : C_MUTED);
        canvas.drawString(tabs[i], x + tw / 2, 105);
        x += tw + 16;
    }
}

static void drawAudioTools()
{
    drawTopBar("DJ // AUDIO STUDIO", true, C_VIOLET);
    static const char *TABS[4] = { "TRACK ID", "BPM // PITCH", "CAMELOT // KEYS", "SOUNDCHECK RTA" };
    drawSubTabs(TABS, 4, C_VIOLET);

    if (s_tab == 0) {
        /* TRACK ID & SETLIST LOGGER */
        drawCyberCard(24, 146, W - 48, 118, C_SURF2, C_VIOLET, C_GOLD, 20);
        char hdr[80];
        snprintf(hdr, sizeof(hdr), "%.1f BPM   //   %s %s   //   %u dB SPL",
                 s_bpm, CAM_CODE[s_cam_idx], KEY_NAME[s_cam_idx], s_spl_db);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(C_GOLD);
        canvas.drawString(hdr, 52, 188);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextColor(C_MUTED);
        canvas.drawString("1-Tap bookmarks live BPM, Camelot Key & Timestamp to your setlist log", 52, 234);

        int y = 282;
        for (int i = s_tag_cnt - 1, shown = 0; i >= 0 && shown < 4; i--, shown++) {
            canvas.fillRoundRect(24, y, W - 48, 68, 16, C_SURF);
            canvas.drawRoundRect(24, y, W - 48, 68, 16, C_BDR);
            canvas.fillRoundRect(24, y + 10, 6, 48, 3, C_VIOLET);
            canvas.setFont(&fonts::FreeSansBold12pt7b);
            canvas.setTextDatum(middle_left);
            canvas.setTextColor(C_TEXT);
            canvas.drawString(s_tags[i].label, 48, y + 34);
            char meta[64];
            snprintf(meta, sizeof(meta), "%.1f BPM  //  %s %s  //  %02lu:%02lu",
                     s_tags[i].bpm, CAM_CODE[s_tags[i].cam], KEY_NAME[s_tags[i].cam],
                     (unsigned long)(s_tags[i].ts_sec / 60), (unsigned long)(s_tags[i].ts_sec % 60));
            canvas.setTextDatum(middle_right);
            canvas.setTextColor(C_GOLD);
            canvas.drawString(meta, W - 48, y + 34);
            y += 78;
        }
        if (s_tag_cnt == 0) {
            canvas.setFont(&fonts::FreeSansBold18pt7b);
            canvas.setTextDatum(middle_center);
            canvas.setTextColor(C_MUTED);
            canvas.drawString("NO TRACKS LOGGED YET — TAP BELOW TO BOOKMARK", W / 2, 430);
        }

        canvas.fillRoundRect(48, H - 94, W - 96, 68, 34, C_VIOLET);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_BG);
        canvas.drawString("1-TAP LOG TRACK ID & SETLIST MARKER", W / 2, H - 60);

    } else if (s_tab == 1) {
        /* BPM + TAP-TEMPO + CDJ PITCH % CALCULATOR */
        drawCyberCard(24, 146, 596, 330, C_SURF, s_beat_hit ? C_GOLD : C_VIOLET, C_GOLD, 24);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(C_MUTED);
        canvas.drawString("LIVE MICROPHONE / TAP BPM", 54, 184);
        char bstr[16];
        snprintf(bstr, sizeof(bstr), "%.1f", s_bpm);
        canvas.setFont(&fonts::FreeSansBold24pt7b);
        canvas.setTextSize(2.2f);
        canvas.setTextColor(s_beat_hit ? C_GOLD : C_TEXT);
        canvas.drawString(bstr, 54, 286);
        canvas.setTextSize(1.0f);

        canvas.fillRoundRect(54, 386, 250, 64, 32, C_VIOLET);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_BG);
        canvas.drawString("TAP TEMPO", 179, 418);

        canvas.fillRoundRect(326, 386, 260, 64, 32, C_SURF2);
        canvas.drawRoundRect(326, 386, 260, 64, 32, C_GOLD);
        canvas.setTextColor(C_GOLD);
        canvas.drawString("1/2x  |  2x", 456, 418);

        /* Right: CDJ Pitch Fader % Calculator */
        drawCyberCard(660, 146, 596, 330, C_SURF, C_CRIMSON, C_CRIMSON, 24);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(C_MUTED);
        canvas.drawString("CDJ PITCH FADER CALCULATOR", 690, 184);
        float pct = ((float)s_tgt_bpm - s_bpm) / (s_bpm > 20.0f ? s_bpm : 128.0f) * 100.0f;
        char pstr[24];
        snprintf(pstr, sizeof(pstr), "%+.2f%%", pct);
        canvas.setFont(&fonts::FreeSansBold24pt7b);
        canvas.setTextSize(2.0f);
        canvas.setTextColor(fabsf(pct) < 0.2f ? C_EMERALD : fabsf(pct) > 6.0f ? C_CRIMSON : C_GOLD);
        canvas.drawString(pstr, 690, 286);
        canvas.setTextSize(1.0f);

        canvas.fillRoundRect(690, 386, 110, 64, 32, C_SURF2);
        canvas.drawRoundRect(690, 386, 110, 64, 32, C_CRIMSON);
        canvas.setFont(&fonts::FreeSansBold24pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_TEXT);
        canvas.drawString("-", 745, 418);

        char tstr[24];
        snprintf(tstr, sizeof(tstr), "TARGET %d", s_tgt_bpm);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextColor(C_TEXT);
        canvas.drawString(tstr, 958, 418);

        canvas.fillRoundRect(1116, 386, 110, 64, 32, C_SURF2);
        canvas.drawRoundRect(1116, 386, 110, 64, 32, C_EMERALD);
        canvas.setFont(&fonts::FreeSansBold24pt7b);
        canvas.setTextColor(C_TEXT);
        canvas.drawString("+", 1171, 418);

        /* Bottom 12-semitone live chromagram */
        drawCyberCard(24, 496, W - 48, 200, C_SURF, C_BDR, C_VIOLET, 20);
        for (int i = 0; i < 12; i++) {
            int bh = max(10, (int)(s_chroma[i] * 145 / 100));
            int bx = 64 + i * 96;
            uint32_t bc = (i % 3 == 0) ? C_CRIMSON : (i % 3 == 1) ? C_VIOLET : C_GOLD;
            canvas.fillRoundRect(bx, 672 - bh, 68, bh, 8, bc);
            canvas.fillRect(bx, 672 - bh, 68, 4, C_TEXT);
        }

    } else if (s_tab == 2) {
        /* INTERACTIVE CAMELOT WHEEL + GIANT GLOWING 12-KEY PIANO KEYBOARD */
        uint8_t ring = (s_cam_idx >= 12) ? 12 : 0;
        uint8_t pos  = s_cam_idx % 12;
        uint8_t m1   = ring + ((pos + 11) % 12);
        uint8_t p1   = ring + ((pos + 1) % 12);
        uint8_t rel  = (ring == 0 ? 12 : 0) + pos;
        uint8_t bst  = ring + ((pos + 2) % 12);

        drawCyberCard(24, 146, W - 48, 160, C_SURF, C_VIOLET, C_GOLD, 22);
        /* < Key > Stepper */
        canvas.fillRoundRect(46, 182, 86, 86, 22, C_SURF2);
        canvas.drawRoundRect(46, 182, 86, 86, 22, C_CRIMSON);
        canvas.setFont(&fonts::FreeSansBold24pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_TEXT);
        canvas.drawString("<", 89, 225);

        char kstr[20];
        snprintf(kstr, sizeof(kstr), "%s  %s", CAM_CODE[s_cam_idx], KEY_NAME[s_cam_idx]);
        canvas.setTextColor(C_GOLD);
        canvas.drawString(kstr, 290, 225);

        canvas.fillRoundRect(444, 182, 86, 86, 22, C_SURF2);
        canvas.drawRoundRect(444, 182, 86, 86, 22, C_CRIMSON);
        canvas.setTextColor(C_TEXT);
        canvas.drawString(">", 487, 225);

        /* 3 Harmonic Mix Cards */
        const char *ml[3] = { "SMOOTH MIX", "MOOD FLIP", "ENERGY BOOST" };
        char mv[3][16];
        snprintf(mv[0], 16, "%s / %s", CAM_CODE[m1], CAM_CODE[p1]);
        snprintf(mv[1], 16, "%s %s", CAM_CODE[rel], KEY_NAME[rel]);
        snprintf(mv[2], 16, "%s %s", CAM_CODE[bst], KEY_NAME[bst]);
        uint32_t mc[3] = { C_CYAN, C_VIOLET, C_EMERALD };
        for (int i = 0; i < 3; i++) {
            int px = 568 + i * 224;
            canvas.fillRoundRect(px, 170, 206, 112, 18, C_INSET);
            canvas.drawRoundRect(px, 170, 206, 112, 18, mc[i]);
            canvas.setFont(&fonts::FreeSansBold9pt7b);
            canvas.setTextColor(C_MUTED);
            canvas.drawString(ml[i], px + 103, 198);
            canvas.setFont(&fonts::FreeSansBold18pt7b);
            canvas.setTextColor(mc[i]);
            canvas.drawString(mv[i], px + 103, 244);
        }

        /* Scale Mode Pill */
        canvas.fillRoundRect(24, 322, W - 48, 56, 28, C_SURF2);
        canvas.drawRoundRect(24, 322, W - 48, 56, 28, C_GOLD);
        char sm[64];
        snprintf(sm, sizeof(sm), "PRODUCER SCALE:  %s   (TAP TO CYCLE 6 SCALES)", SCALE_NAMES[s_scale_mode]);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_GOLD);
        canvas.drawString(sm, W / 2, 350);

        /* GIANT GLOWING 12-KEY PIANO KEYBOARD STRIP */
        drawCyberCard(24, 394, W - 48, 304, C_INSET, C_BDR, C_VIOLET, 22);
        uint16_t mask = scaleMask(CAM_ROOT[s_cam_idx], s_scale_mode);
        uint8_t root  = CAM_ROOT[s_cam_idx];
        static const uint8_t WPC[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const char   *WNM[7] = { "C", "D", "E", "F", "G", "A", "B" };
        static const int8_t  BPC[6] = { 1, 3, -1, 6, 8, 10 };

        int kw = 160, kx0 = 80, ky0 = 420, kh = 250;
        for (int i = 0; i < 7; i++) {
            uint8_t pc = WPC[i];
            bool in_s = (mask & (1U << pc)) != 0;
            bool is_r = (pc == root);
            uint32_t fill = is_r ? C_GOLD : in_s ? C_VIOLET : 0x1D1622;
            int x = kx0 + i * kw;
            canvas.fillRoundRect(x + 6, ky0, kw - 12, kh, 14, fill);
            canvas.drawRoundRect(x + 6, ky0, kw - 12, kh, 14, is_r ? C_TEXT : C_CRIMSON);
            canvas.setFont(&fonts::FreeSansBold18pt7b);
            canvas.setTextDatum(middle_center);
            canvas.setTextColor((is_r || in_s) ? C_BG : C_MUTED);
            canvas.drawString(WNM[i], x + kw / 2, ky0 + kh - 36);
        }
        for (int i = 0; i < 6; i++) {
            if (BPC[i] < 0) continue;
            uint8_t pc = (uint8_t)BPC[i];
            bool in_s = (mask & (1U << pc)) != 0;
            bool is_r = (pc == root);
            uint32_t fill = is_r ? C_GOLD : in_s ? C_CRIMSON : C_BG;
            int x = kx0 + (i + 1) * kw - 48;
            canvas.fillRoundRect(x, ky0, 96, 148, 12, fill);
            canvas.drawRoundRect(x, ky0, 96, 148, 12, is_r ? C_TEXT : in_s ? C_RED_GLOW : C_BDR);
        }

    } else {
        /* SOUNDCHECK RTA + LOW/MID/HIGH + BOOTH SPL */
        const char *zone = (s_spl_db >= 102) ? "REDLINE!" : (s_spl_db >= 94) ? "EARPLUGS" : (s_spl_db >= 85) ? "CAUTION" : "SAFE";
        uint32_t zcol = (s_spl_db >= 102) ? C_CRIMSON : (s_spl_db >= 94) ? C_AMBER : (s_spl_db >= 85) ? C_GOLD : C_EMERALD;

        drawCyberCard(24, 146, W - 48, 86, C_SURF2, zcol, zcol, 20);
        char sbuf[72];
        snprintf(sbuf, sizeof(sbuf), "BOOTH SPL:  %u dB   (PEAK %u dB)   //   %s", s_spl_db, s_peak_db, zone);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(zcol);
        canvas.drawString(sbuf, 52, 189);

        drawCyberCard(24, 248, W - 48, 300, C_SURF, C_BDR, C_VIOLET, 22);
        static const char *BAND_LBL[12] = { "65","110","175","260","400","620","950","1k4","2k2","3k3","4k8","6k8" };
        for (int i = 0; i < 12; i++) {
            int bh = max(12, (int)(s_eq[i] * 220 / 100));
            int bx = 66 + i * 96;
            uint32_t c = (s_eq[i] > 75) ? C_CRIMSON : (s_eq[i] > 45) ? C_GOLD : C_VIOLET;
            canvas.fillRoundRect(bx, 506 - bh, 66, bh, 8, c);
            canvas.fillRect(bx, 506 - bh, 66, 4, C_TEXT);
            canvas.setFont(&fonts::FreeSansBold9pt7b);
            canvas.setTextDatum(middle_center);
            canvas.setTextColor(C_MUTED);
            canvas.drawString(BAND_LBL[i], bx + 33, 526);
        }

        drawCyberCard(24, 564, W - 48, 132, C_SURF2, C_BDR, C_GOLD, 20);
        const char *bl[3] = { "LOW", "MID", "HIGH" };
        int bv[3] = { s_low_pct, s_mid_pct, s_high_pct };
        uint32_t bc[3] = { C_CRIMSON, C_GOLD, C_CYAN };
        for (int i = 0; i < 3; i++) {
            int bx = 56 + i * 396;
            char t[24];
            snprintf(t, sizeof(t), "%s  %d%%", bl[i], bv[i]);
            canvas.setFont(&fonts::FreeSansBold12pt7b);
            canvas.setTextDatum(middle_left);
            canvas.setTextColor(bc[i]);
            canvas.drawString(t, bx, 602);
            drawLedBar(bx, 632, 340, 34, bv[i], bc[i]);
        }
    }
}

static void drawRedTeam()
{
    drawTopBar("RED TEAM // WI-FI 6 RECON", true, C_CRIMSON);
    canvas.fillRoundRect(W - 220, 82, 196, 44, 22, C_CRIMSON);
    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(C_BG);
    canvas.drawString("RESCAN APs", W - 122, 104);

    char hdr[64];
    snprintf(hdr, sizeof(hdr), "LIVE ESP32-C6 WI-FI 6 SCAN  //  %d NETWORKS (%d OPEN)", s_ap_cnt, s_ap_open);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(C_GOLD);
    canvas.drawString(hdr, 28, 104);

    int y = 142;
    for (int i = 0; i < s_ap_cnt && i < 7; i++) {
        WifiAp &a = s_aps[i];
        uint32_t gc = (strcmp(a.auth, "OPEN") == 0 || strcmp(a.auth, "WEP") == 0) ? C_CRIMSON :
                      (strcmp(a.auth, "WPA3") == 0) ? C_EMERALD : C_GOLD;
        canvas.fillRoundRect(24, y, W - 48, 72, 16, C_SURF);
        canvas.drawRoundRect(24, y, W - 48, 72, 16, C_BDR);
        canvas.fillRoundRect(24, y + 10, 6, 52, 3, gc);

        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(C_TEXT);
        canvas.drawString(a.ssid, 48, y + 26);

        char sub[64];
        snprintf(sub, sizeof(sub), "CH %02d  //  %s", a.ch, a.bssid);
        canvas.setFont(&fonts::FreeSansBold9pt7b);
        canvas.setTextColor(C_MUTED);
        canvas.drawString(sub, 48, y + 52);

        canvas.fillRoundRect(W - 440, y + 18, 108, 36, 18, C_INSET);
        canvas.drawRoundRect(W - 440, y + 18, 108, 36, 18, gc);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(gc);
        canvas.drawString(a.auth, W - 386, y + 36);

        char rb[16];
        snprintf(rb, sizeof(rb), "%d dBm", a.rssi);
        canvas.setTextDatum(middle_right);
        canvas.drawString(rb, W - 210, y + 36);
        int pct = max(10, min(100, (a.rssi + 100) * 100 / 60));
        drawLedBar(W - 194, y + 24, 150, 24, pct, gc);
        y += 80;
    }
    if (s_ap_cnt == 0) {
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_CRIMSON);
        canvas.drawString("SWEEPING 2.4 / 5 GHZ CHANNELS...", W / 2, 380);
    }
}

static void drawBlueOrLora(bool isLora)
{
    drawTopBar(isLora ? "LORA MESH // DUAL BRIDGE" : "BLUE TEAM // SURVEILLANCE", true, isLora ? C_EMERALD : C_CYAN);
    drawCyberCard(40, 110, W - 80, 540, C_SURF, isLora ? C_EMERALD : C_CYAN, isLora ? C_EMERALD : C_CYAN, 26);
    canvas.drawJpg(isLora ? icon_lora_jpg : icon_blue_jpg, isLora ? icon_lora_jpg_len : icon_blue_jpg_len, 90, 170);

    canvas.setFont(&fonts::FreeSansBold24pt7b);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(C_TEXT);
    canvas.drawString(isLora ? "MESHTASTIC + MESHCORE" : "ANTI-SURVEILLANCE WATCH", 330, 210);

    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextColor(C_MUTED);
    if (isLora) {
        canvas.drawString("Connect Tab5 to your T-Deck OBSIDIA AP (192.168.4.1)", 330, 275);
        canvas.drawString("to mirror live SX1262 Meshtastic + MeshCore packets,", 330, 312);
        canvas.drawString("node RSSI/SNR, and 915 MHz chat onto this 5-inch HD screen.", 330, 349);
    } else {
        canvas.drawString("Detects AirTags, Flock Safety LPR, Axon Bodycams, Meta Glasses,", 330, 275);
        canvas.drawString("SmartTags, Tile, Flipper Zero & Wi-Fi Deauth / Evil Twins.", 330, 312);
        canvas.drawString("Pair with T-Deck or T-Dongle-C5 over Wi-Fi for full RF IDS.", 330, 349);
    }
}

static void drawSystem()
{
    drawTopBar("SYSTEM // ANUBIS DARKWATCH", true, C_CRIMSON);

    /* Left: BIG 180x180 Luxury Gold-Rimmed Anubis Brand Seal */
    drawCyberCard(24, 96, 420, 590, C_SURF, C_CRIMSON, C_GOLD, 26);
    canvas.drawJpg(anubis_seal_jpg, anubis_seal_jpg_len, 144, 166);
    canvas.setFont(&fonts::FreeSansBold24pt7b);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(C_CRIMSON);
    canvas.drawString("OBSIDIA", 236, 412);
    canvas.setTextColor(C_TEXT);
    canvas.drawString("OBSIDIA", 234, 410);
    canvas.setFont(&fonts::FreeSansBold12pt7b);
    canvas.setTextColor(C_GOLD);
    canvas.drawString("M5STACK TAB5 // v2.2 HD", 234, 464);
    canvas.setTextColor(C_MUTED);
    canvas.drawString("ESP32-P4 400MHz + ESP32-C6", 234, 506);
    char bat[32];
    snprintf(bat, sizeof(bat), "BATTERY: %d%%", M5.Power.getBatteryLevel());
    canvas.setTextColor(C_EMERALD);
    canvas.drawString(bat, 234, 558);

    /* Right: Interactive Controls */
    const char *titles[3] = { "DISPLAY BRIGHTNESS", "HIEROGLYPH MATRIX RAIN", "WI-FI 6 RECON SCANNER" };
    char vals[3][24];
    snprintf(vals[0], 24, "%d%%", s_bright);
    snprintf(vals[1], 24, "%s", s_rain_mode == 0 ? "OFF" : s_rain_mode == 1 ? "SUBTLE" : "HIGH");
    snprintf(vals[2], 24, "%d APs", s_ap_cnt);
    uint32_t cols[3] = { C_GOLD, C_CRIMSON, C_CYAN };

    for (int i = 0; i < 3; i++) {
        int y = 110 + i * 160;
        drawCyberCard(470, y, W - 494, 134, C_SURF2, C_BDR, cols[i], 22);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        canvas.setTextDatum(middle_left);
        canvas.setTextColor(C_TEXT);
        canvas.drawString(titles[i], 506, y + 67);

        canvas.fillRoundRect(W - 230, y + 36, 174, 62, 31, cols[i]);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_BG);
        canvas.drawString(vals[i], W - 143, y + 67);
    }
}

/* =========================================================================
 * TOUCH & SWIPE INPUT HANDLER
 * ========================================================================= */
static void handleTouch()
{
    static bool was_down = false;
    static int sx = 0, lx = 0, ly = 0;
    auto t = M5.Touch.getDetail();

    if (t.isPressed()) {
        if (!was_down) { was_down = true; sx = t.x; }
        lx = t.x; ly = t.y;
        return;
    }
    if (!was_down) return;
    was_down = false;

    int dx = lx - sx;
    if (!s_in_tool) {
        if (dx < -90) { s_pil = (s_pil + 1) % PIL_COUNT; return; }
        if (dx > 90)  { s_pil = (s_pil + PIL_COUNT - 1) % PIL_COUNT; return; }
        if (lx < 96)  { s_pil = (s_pil + PIL_COUNT - 1) % PIL_COUNT; return; }
        if (lx > W - 96) { s_pil = (s_pil + 1) % PIL_COUNT; return; }
        if (ly > 90) { s_in_tool = true; s_tab = 0; return; }
    } else {
        /* Top-left < BACK */
        if (lx < 180 && ly < 74) { s_in_tool = false; return; }

        if (s_pil == PIL_AUDIO) {
            if (ly >= 76 && ly <= 136) {
                int idx = (lx - 24) / 256;
                if (idx >= 0 && idx < 4) s_tab = idx;
                return;
            }
            if (s_tab == 0 && ly >= H - 104) {
                if (s_tag_cnt < 8) {
                    TrackTag &tg = s_tags[s_tag_cnt++];
                    tg.ts_sec = millis() / 1000;
                    tg.bpm = s_bpm;
                    tg.cam = s_cam_idx;
                    snprintf(tg.label, sizeof(tg.label), "TRACK ID #%d (%s)", s_tag_cnt, CAM_CODE[s_cam_idx]);
                    showToast("TRACK ID LOGGED!");
                }
            } else if (s_tab == 1) {
                if (ly >= 370 && ly <= 465) {
                    if (lx >= 54 && lx <= 304) {
                        uint32_t now = millis();
                        if (now - s_last_tap >= 300 && now - s_last_tap <= 1100) {
                            s_bpm = s_bpm * 0.4f + (60000.0f / (float)(now - s_last_tap)) * 0.6f;
                        }
                        s_last_tap = now; s_beat_hit = true;
                    } else if (lx >= 326 && lx <= 586) {
                        s_bpm = (s_bpm < 105.0f) ? s_bpm * 2.0f : s_bpm * 0.5f;
                    } else if (lx >= 690 && lx <= 800) {
                        s_tgt_bpm = max(70, s_tgt_bpm - 1);
                    } else if (lx >= 1116 && lx <= 1226) {
                        s_tgt_bpm = min(190, s_tgt_bpm + 1);
                    }
                }
            } else if (s_tab == 2) {
                if (ly >= 165 && ly <= 290) {
                    if (lx < 160) s_cam_idx = (s_cam_idx + 23) % 24;
                    else if (lx > 420 && lx < 560) s_cam_idx = (s_cam_idx + 1) % 24;
                } else if (ly >= 316 && ly <= 386) {
                    s_scale_mode = (s_scale_mode + 1) % 6;
                    showToast(SCALE_NAMES[s_scale_mode]);
                }
            }
        } else if (s_pil == PIL_RED && lx > W - 240 && ly < 135) {
            WiFi.scanNetworks(true, true);
            showToast("RESCANNING WI-FI 6...");
        } else if (s_pil == PIL_SYS && lx > 460) {
            if (ly >= 110 && ly <= 244) {
                s_bright = (s_bright >= 90) ? 40 : (s_bright >= 70) ? 100 : 75;
                M5.Display.setBrightness((uint8_t)(s_bright * 255 / 100));
            } else if (ly >= 270 && ly <= 404) {
                s_rain_mode = (s_rain_mode + 1) % 3;
            } else if (ly >= 430 && ly <= 564) {
                WiFi.scanNetworks(true, true);
                showToast("WI-FI 6 SCAN STARTED");
            }
        }
    }
}

/* =========================================================================
 * CINEMATIC HD ANUBIS BOOT SPLASH
 * ========================================================================= */
static void playBootSplash()
{
    for (int i = 1; i <= 20; i++) {
        canvas.fillScreen(C_BG);
        drawHieroglyphRain((uint32_t)i * 80, C_CRIMSON);
        canvas.drawJpg(obsidia_hero_jpg, obsidia_hero_jpg_len, (W - 960) / 2, 34);
        canvas.setFont(&fonts::FreeSansBold24pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_CRIMSON);
        canvas.drawString("OBSIDIA", W / 2 + 2, 600);
        canvas.setTextColor(C_TEXT);
        canvas.drawString("OBSIDIA", W / 2, 598);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextColor(C_GOLD);
        canvas.drawString("ANUBIS DARKWATCH  //  TAB5 HD", W / 2, 646);

        int pw = (i * 420) / 20;
        canvas.fillRoundRect(W / 2 - 210, 676, 420, 10, 5, C_SURF2);
        canvas.fillRoundRect(W / 2 - 210, 676, pw, 10, 5, (i > 12) ? C_GOLD : C_CRIMSON);
        canvas.pushSprite(0, 0);
        delay(45);
    }
    delay(450);
}

void setup()
{
    auto cfg = M5.config();
    cfg.internal_mic = true;
    cfg.internal_spk = false; /* Keep Mic active for live Audio DSP */
    M5.begin(cfg);
    M5.Display.setRotation(3); /* Landscape 1280x720 */
    M5.Display.setBrightness((uint8_t)(s_bright * 255 / 100));

    canvas.setColorDepth(16);
    canvas.setPsram(true);
    canvas.createSprite(W, H);

    s_mic_ok = M5.Mic.begin();
    playBootSplash();

    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false);
    s_wifi_ready = true;
    WiFi.scanNetworks(true, true);
}

void loop()
{
    M5.update();
    handleTouch();
    pollAudioDsp();
    pollWifiRecon();

    uint32_t now = millis();
    canvas.fillScreen(C_BG);
    drawHieroglyphRain(now, pillarAccent(s_pil));

    if (!s_in_tool) {
        drawHome();
    } else {
        if (s_pil == PIL_AUDIO) drawAudioTools();
        else if (s_pil == PIL_RED) drawRedTeam();
        else if (s_pil == PIL_BLUE) drawBlueOrLora(false);
        else if (s_pil == PIL_LORA) drawBlueOrLora(true);
        else drawSystem();
    }

    if (now < s_toast_ms && s_toast[0]) {
        canvas.fillRoundRect(W / 2 - 260, H - 86, 520, 54, 27, C_SURF2);
        canvas.drawRoundRect(W / 2 - 260, H - 86, 520, 54, 27, C_GOLD);
        canvas.setFont(&fonts::FreeSansBold12pt7b);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_GOLD);
        canvas.drawString(s_toast, W / 2, H - 59);
    }

    canvas.pushSprite(0, 0);
    delay(16);
}
