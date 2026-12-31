#include "obsidia_ui.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"
#include "obsidia_assets.h"
#include "scales_cfg.h"
#include "sd_store.h"
#include "oui_makers.h"
#include "ota_update.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_timer.h"
#include "nvs.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* OBSIDIA Cyber-Hacker Red & Black High-Contrast Palette (RGB565) */
#define OB_BG        rgb565(0, 0, 0)         /* Pure pitch black */
#define OB_TOP       rgb565(0, 0, 0)         /* Pure pitch black top bar */
#define OB_SURF      rgb565(8, 4, 7)         /* Deep obsidian-crimson black */
#define OB_SURF2     rgb565(18, 6, 10)       /* Dark crimson-tinted panel */
#define OB_INSET     rgb565(0, 0, 0)         /* Pure black metric inset */
#define OB_BDR       rgb565(96, 20, 34)      /* Dark brand crimson hairline */
#define OB_BDR_DIM   rgb565(48, 14, 22)      /* Subtle dark crimson grid */
#define OB_TEXT      rgb565(255, 255, 255)   /* Pure crisp white */
#define OB_MUTED     rgb565(204, 214, 232)   /* Bright cyber silver */
#define OB_DIM       rgb565(92, 42, 54)      /* Inactive crimson dot */

#define OB_CRIMSON   rgb565(255, 20, 60)     /* Signature Brand Neon Crimson */
#define OB_RED_GLOW  rgb565(255, 68, 96)     /* Hot Crimson Highlight */
#define OB_GOLD      rgb565(255, 212, 40)    /* Laser Gold */
#define OB_CYAN      rgb565(0, 248, 255)     /* Electric Cyan (Blue Team) */
#define OB_VIOLET    rgb565(212, 68, 255)    /* Hyper Violet (DJ / Audio) */
#define OB_EMERALD   rgb565(0, 255, 118)     /* Matrix Emerald (LoRa Mesh) */
#define OB_AMBER     rgb565(255, 168, 0)     /* Vivid Amber */

typedef enum {
    LVL_HOME = 0,
    LVL_TOOL_CAROUSEL,
    LVL_ACTIVE_TOOL,
} ui_level_t;

typedef enum {
    PIL_BLUE = 0,
    PIL_RED,
    PIL_AUDIO,
    PIL_LORA,
    PIL_SYSTEM,
    PIL_COUNT
} ui_pillar_t;

static ui_level_t  s_lvl = LVL_HOME;
static int         s_pil = PIL_BLUE;
static int         s_tool = 0;

static char        s_chat_buf[100] = {0};
static int         s_chat_len = 0;
static uint32_t    s_toast_until = 0;
static char        s_toast[48] = {0};
static int         s_scroll = 0;      /* first visible row of the active tool's list */
static int         s_sys_sel = 0;     /* highlighted SYSTEM row (trackball / keyboard nav) */

/* ZIGBEE // THREAD needs the 802.15.4 radio of the C5 boards */
#if BOARD_HAS_802154 || defined(OBSIDIA_SHOT_ALL_TOOLS)
#define OB_HAS_MESH_TOOL 1
#else
#define OB_HAS_MESH_TOOL 0
#endif

static int tool_count_for(int pil)
{
    switch (pil) {
    case PIL_BLUE:   return OB_HAS_MESH_TOOL ? 7 : 6;
    case PIL_RED:    return 4;
    case PIL_AUDIO:  return 4;
    case PIL_LORA:   return 2;
    case PIL_SYSTEM: return 1;
    default:         return 1;
    }
}

static uint16_t pillar_accent(int pil)
{
    switch (pil) {
    case PIL_BLUE:   return OB_CYAN;
    case PIL_RED:    return OB_CRIMSON;
    case PIL_AUDIO:  return OB_VIOLET;
    case PIL_LORA:   return OB_EMERALD;
    default:         return OB_CRIMSON; /* System anchored in signature Red & Black */
    }
}

static const char *pillar_title(int pil)
{
    switch (pil) {
    case PIL_BLUE:   return "BLUE TEAM";
    case PIL_RED:    return "RED TEAM";
    case PIL_AUDIO:  return "DJ // AUDIO";
    case PIL_LORA:   return "LORA MESH";
    default:         return "SYSTEM";
    }
}

static void show_toast(const char *msg, uint32_t now_ms)
{
    snprintf(s_toast, sizeof(s_toast), "%s", msg);
    s_toast_until = now_ms + 1800;
}

/* =========================================================================
 * EGYPTIAN HIEROGLYPH MATRIX RAIN (16 custom 7x9 hieroglyphs, 30 FPS)
 * ========================================================================= */
static const uint8_t HIEROGLYPHS[16][9] = {
    /* 0: Ankh */
    { 0x1C, 0x22, 0x22, 0x1C, 0x08, 0x3E, 0x08, 0x08, 0x08 },
    /* 1: Eye of Horus */
    { 0x00, 0x3E, 0x41, 0x5D, 0x49, 0x3E, 0x14, 0x22, 0x01 },
    /* 2: Djed Pillar */
    { 0x3E, 0x08, 0x3E, 0x08, 0x3E, 0x1C, 0x1C, 0x3E, 0x7F },
    /* 3: Pyramid + Sun */
    { 0x08, 0x00, 0x08, 0x1C, 0x1C, 0x3E, 0x3E, 0x7F, 0x7F },
    /* 4: Scarab */
    { 0x22, 0x1C, 0x3E, 0x7F, 0x3E, 0x7F, 0x3E, 0x1C, 0x22 },
    /* 5: Water Waves (N) */
    { 0x00, 0x2A, 0x55, 0x00, 0x2A, 0x55, 0x00, 0x2A, 0x55 },
    /* 6: Feather of Ma'at */
    { 0x0C, 0x1E, 0x1E, 0x1C, 0x1C, 0x0C, 0x08, 0x08, 0x1C },
    /* 7: Sun Disc (Ra) */
    { 0x00, 0x1C, 0x22, 0x49, 0x49, 0x49, 0x22, 0x1C, 0x00 },
    /* 8: Star (Seba) */
    { 0x08, 0x08, 0x49, 0x2A, 0x1C, 0x2A, 0x49, 0x08, 0x08 },
    /* 9: Was Scepter */
    { 0x30, 0x58, 0x08, 0x08, 0x08, 0x08, 0x08, 0x14, 0x22 },
    /* 10: Shen Ring */
    { 0x00, 0x1C, 0x22, 0x41, 0x41, 0x22, 0x1C, 0x7F, 0x00 },
    /* 11: Reed Leaf */
    { 0x0C, 0x1C, 0x1E, 0x1E, 0x1C, 0x18, 0x18, 0x18, 0x18 },
    /* 12: Crook (Heka) */
    { 0x1C, 0x22, 0x20, 0x10, 0x08, 0x08, 0x08, 0x08, 0x08 },
    /* 13: Scarab Wings / Horizon */
    { 0x00, 0x08, 0x1C, 0x08, 0x00, 0x63, 0x77, 0x7F, 0x7F },
    /* 14: Jackal Silhouette */
    { 0x28, 0x28, 0x3C, 0x3E, 0x1C, 0x1C, 0x18, 0x18, 0x38 },
    /* 15: Uraeus Cobra */
    { 0x1C, 0x2A, 0x3E, 0x1C, 0x08, 0x10, 0x1E, 0x02, 0x3E },
};

static void draw_hieroglyph(int x, int y, uint8_t idx, uint16_t col)
{
    const uint8_t *g = HIEROGLYPHS[idx & 15];
    for (int r = 0; r < 9; r++) {
        uint8_t row = g[r];
        if (!row) continue;
        for (int c = 0; c < 7; c++) {
            if (row & (1 << (6 - c))) {
                gfx_px(x + c, y + r, col);
            }
        }
    }
}

static void draw_hieroglyph_rain(uint32_t now_ms, uint16_t accent, bool subtle)
{
    const int cols = 29;
    const int cell_h = 12;
    const int rows_total = 26;
    uint16_t head_col  = subtle ? gfx_blend(OB_BG, OB_RED_GLOW, 150) : OB_RED_GLOW;
    uint16_t spark_col = subtle ? gfx_blend(OB_BG, accent, 120)      : accent;
    uint16_t mid_col   = subtle ? rgb565(92, 8, 22)                  : rgb565(175, 14, 42);
    uint16_t tail_col  = subtle ? rgb565(42, 4, 10)                  : rgb565(80, 6, 18);
    uint16_t faint_col = subtle ? rgb565(20, 2, 5)                   : rgb565(36, 3, 9);

    for (int c = 0; c < cols; c++) {
        uint32_t seed = (uint32_t)(c * 2654435761UL) ^ 0xA51B3C7DU;
        uint32_t speed = 75 + (seed % 95); /* ms per cell step */
        uint32_t step = (now_ms / speed) + ((seed >> 8) % rows_total);
        int head_row = (int)(step % rows_total);
        int trail_len = 5 + (int)((seed >> 16) % 5);
        int x = 3 + c * 11;

        for (int t = 0; t < trail_len; t++) {
            int rr = head_row - t;
            if (rr < 0 || rr >= 20) continue;
            int y = 2 + rr * cell_h;
            if (!gfx_band_visible(y, 9)) continue; /* rendered once per band: cull early */
            uint8_t glyph = (uint8_t)(((seed >> 4) + (uint32_t)rr * 7U + (t == 0 ? (now_ms / 180) : 0)) & 15U);
            uint16_t col;
            if (t == 0)      col = ((c % 5) == 0) ? spark_col : head_col;
            else if (t == 1) col = mid_col;
            else if (t < trail_len - 1) col = tail_col;
            else             col = faint_col;
            draw_hieroglyph(x, y, glyph, col);
        }
    }
}

/* Rounded corner radius for a card of this height */
static int card_r(int h) { return h >= 30 ? 10 : h / 2; }

/* Rounded filled shape (bars, buttons, badges, stripes): soft corners everywhere */
static void ob_fill(int x, int y, int w, int h, uint16_t col)
{
    int r = (w < h ? w : h) / 2;
    if (r > 7) r = 7;
    gfx_fill_round_rect_aa(x, y, w, h, r, col, 255);
}
static void ob_rect(int x, int y, int w, int h, uint16_t col)
{
    gfx_round_rect_aa(x, y, w, h, card_r(h), col);
}

/* Rounded glass HUD card: translucent obsidian fill, hairline border, and the
 * accent colour on curved corner brackets */
static void draw_cyber_box(int x, int y, int w, int h, uint16_t fill, uint16_t bdr, uint16_t bracket_col, int clen)
{
    int r = card_r(h);
    uint8_t a = (fill == OB_SURF) ? 198 : (fill == OB_SURF2) ? 224 : 255;
    gfx_fill_round_rect_aa(x, y, w, h, r, fill, a);
    gfx_round_rect_aa(x, y, w, h, r, bdr);
    if (clen > 0 && bracket_col != bdr) gfx_round_corners_aa(x, y, w, h, r, clen, h >= 30 ? 2 : 1, bracket_col);
}

/* Rounded segmented LED meter */
static void draw_led_bar(int x, int y, int w, int h, int pct, uint16_t col)
{
    int segs = 10;
    int sw = (w - (segs - 1) * 2) / segs;
    if (sw < 3) sw = 3;
    int lit = (pct * segs + 50) / 100;
    for (int i = 0; i < segs; i++) {
        int sx = x + i * (sw + 2);
        uint16_t sc = (i < lit) ? col : OB_BDR_DIM;
        gfx_fill_round_rect_aa(sx, y, sw, h, 2, sc, 255);
    }
}

static void draw_top_bar(const rf_state_t *rf, const lora_state_t *lr,
                         const char *title, bool show_back, uint16_t accent)
{
    gfx_fill_rect(0, 0, SCREEN_W, 27, OB_TOP);
    /* Signature brand neon crimson underline */
    gfx_hline(0, 26, SCREEN_W, OB_CRIMSON);
    gfx_hline(0, 27, SCREEN_W, OB_BDR_DIM);

    if (show_back) {
        draw_cyber_box(6, 3, 56, 20, OB_SURF2, OB_CRIMSON, OB_RED_GLOW, 5);
        gfx_rtext_center(34, 7, "< BACK", OB_TEXT, RFONT_SM);
        gfx_rtext(69, 6, title, accent, RFONT_MD);
    } else {
        gfx_blit_a4(5, 1, spr_icon_anubis.w, spr_icon_anubis.h,
                    spr_icon_anubis.rgb565, spr_icon_anubis.alpha4);
        gfx_rtext(34, 6, "OBSIDIA", OB_CRIMSON, RFONT_MD);
        gfx_rtext(33, 5, "OBSIDIA", OB_TEXT, RFONT_MD);
    }

    /* Sharp neon hacker status badges */
    int rx = SCREEN_W - 6;
    if (!show_back) {
        uint16_t sd_col = (rf && rf->sd_mounted) ? OB_GOLD : OB_DIM;
        rx -= 28;
        draw_cyber_box(rx, 5, 26, 16, OB_INSET, sd_col, sd_col, 3);
        gfx_rtext_center(rx + 13, 7, "SD", sd_col, RFONT_SM);

        uint16_t lr_col = (lr && lr->hw_present) ? OB_EMERALD : OB_DIM;
        rx -= 38;
        draw_cyber_box(rx, 5, 34, 16, OB_INSET, lr_col, lr_col, 3);
        gfx_rtext_center(rx + 17, 7, "LORA", lr_col, RFONT_SM);

        uint16_t bt_col = (rf && rf->ble_total > 0) ? OB_CYAN : OB_DIM;
        rx -= 28;
        draw_cyber_box(rx, 5, 24, 16, OB_INSET, bt_col, bt_col, 3);
        gfx_rtext_center(rx + 12, 7, "BT", bt_col, RFONT_SM);

        /* Live threat badge: only shown when the Blue Team engine scores something */
        if (rf && rf->threat_score > 0) {
            uint16_t tc = (rf->threat_score >= 40) ? OB_CRIMSON : OB_AMBER;
            char tb[8];
            snprintf(tb, sizeof(tb), "!%u", (unsigned)rf->threat_score);
            rx -= 34;
            draw_cyber_box(rx, 5, 30, 16, tc, tc, OB_TEXT, 3);
            gfx_rtext_center(rx + 15, 7, tb, OB_BG, RFONT_SM);
        }
    } else {
        /* Crisp live status pulse bar on right */
        gfx_fill_round_rect_aa(SCREEN_W - 19, 7, 12, 12, 6, accent, 255);
        gfx_round_rect_aa(SCREEN_W - 21, 5, 16, 16, 8, OB_CRIMSON);
    }
}

static void draw_page_dots(int count, int active, uint16_t accent)
{
    int y = SCREEN_H - 9;
    int sp = 18;
    int sx = SCREEN_W / 2 - ((count - 1) * sp) / 2;
    for (int i = 0; i < count; i++) {
        int cx = sx + i * sp;
        if (i == active) {
            ob_fill(cx - 8, y - 2, 16, 4, accent);
        } else {
            ob_fill(cx - 4, y - 1, 8, 2, OB_DIM);
        }
    }
}

/* =========================================================================
 * LEVEL 1: HOME CAROUSEL (5 Sharp Cyber-Hacker Hero Cards)
 * ========================================================================= */
static void draw_home_carousel(const rf_state_t *rf, const freq_state_t *fq,
                               const lora_state_t *lr)
{
    uint16_t acc = pillar_accent(s_pil);
    draw_top_bar(rf, lr, "OBSIDIA", false, OB_CRIMSON);

    /* Sharp side peek rails with neon crimson chevrons */
    draw_cyber_box(-12, 46, 26, 160, OB_SURF, OB_BDR_DIM, OB_CRIMSON, 4);
    draw_cyber_box(SCREEN_W - 14, 46, 26, 160, OB_SURF, OB_BDR_DIM, OB_CRIMSON, 4);
    gfx_rtext(3, 118, "<", OB_CRIMSON, RFONT_MD);
    gfx_rtext(SCREEN_W - 11, 118, ">", OB_CRIMSON, RFONT_MD);

    /* Main sharp chamfered cyber-HUD card */
    int cx = 20, cy = 34, cw = SCREEN_W - 40, ch = 182;
    draw_cyber_box(cx, cy, cw, ch, OB_SURF, gfx_blend(OB_BDR, acc, 140), acc, 14);
    /* Top glowing neon accent strip */
    ob_fill(cx + 18, cy, cw - 36, 3, acc);
    /* Subtle brand crimson accent ticks on left/right edges */
    gfx_vline(cx, cy + 28, 24, OB_CRIMSON);
    gfx_vline(cx + cw - 1, cy + 28, 24, OB_CRIMSON);

    const obsidia_sprite_t *spr = &spr_icon_blue;
    const char *sub = "ANTI-SURVEILLANCE // DEFENSE";
    const char *cta = "OPEN BLUE TEAM";
    char v0[14] = "0", v1[14] = "0", v2[14] = "LIVE";
    char l0[14] = "ALERTS", l1[14] = "BLE", l2[14] = "IDS";
    uint16_t c0 = OB_CRIMSON, c1 = OB_CYAN, c2 = OB_EMERALD;

    if (s_pil == PIL_BLUE) {
        spr = &spr_icon_blue;
        sub = "ANTI-SURVEILLANCE // DEFENSE";
        cta = "OPEN BLUE TEAM";
        int alerts = (rf ? (rf->ble_trackers + rf->twin_anom + (rf->deauth_pps > 0 ? 1 : 0)) : 0);
        snprintf(v0, sizeof(v0), "%d", alerts);
        snprintf(v1, sizeof(v1), "%u", (unsigned)(rf ? rf->ble_total : 0));
        snprintf(v2, sizeof(v2), "%s", (rf && rf->deauth_pps > 0) ? "ALERT" : "ARMED");
        c0 = (alerts > 0) ? OB_CRIMSON : OB_EMERALD;
        c2 = (rf && rf->deauth_pps > 0) ? OB_CRIMSON : OB_CYAN;
    } else if (s_pil == PIL_RED) {
        spr = &spr_icon_red;
        sub = "RECON // AUDIT // PROBES";
        cta = "OPEN RED TEAM";
        snprintf(v0, sizeof(v0), "%u", (unsigned)(rf ? (rf->ap_2g + rf->ap_5g) : 0));
        snprintf(v1, sizeof(v1), "%u", (unsigned)(rf ? rf->ap_open : 0));
        snprintf(v2, sizeof(v2), "%u", (unsigned)(rf ? rf->probe_count : 0));
        snprintf(l0, sizeof(l0), "APs"); snprintf(l1, sizeof(l1), "OPEN"); snprintf(l2, sizeof(l2), "PROBES");
        c0 = OB_TEXT; c1 = OB_AMBER; c2 = OB_CRIMSON;
    } else if (s_pil == PIL_AUDIO) {
        spr = &spr_icon_music;
        sub = "BPM // KEY // LIVE BOOTH";
        cta = "OPEN DJ DECK";
        if (fq && fq->bpm_x10 >= 200) snprintf(v0, sizeof(v0), "%u.%u", fq->bpm_x10 / 10, fq->bpm_x10 % 10);
        else snprintf(v0, sizeof(v0), "--.-");
        snprintf(v1, sizeof(v1), "%s", fq ? freq_camelot_code(fq->camelot_idx) : "--");
        snprintf(v2, sizeof(v2), "%u%%", (unsigned)(fq ? fq->spl : 0));
        snprintf(l0, sizeof(l0), "BPM"); snprintf(l1, sizeof(l1), "KEY"); snprintf(l2, sizeof(l2), "BOOTH");
        c0 = OB_GOLD; c1 = OB_VIOLET; c2 = (fq && fq->spl > 85) ? OB_CRIMSON : OB_EMERALD;
    } else if (s_pil == PIL_LORA) {
        spr = &spr_icon_lora;
        sub = "MESHTASTIC // MESHCORE";
        cta = "OPEN LORA MESH";
        static const char *MODE_SHORT[] = { "BOTH", "MT", "MC", "OFF" };
        snprintf(v0, sizeof(v0), "%s", lr ? MODE_SHORT[lr->mode < LORA_MODE_COUNT ? lr->mode : 3] : "OFF");
        snprintf(v1, sizeof(v1), "%u", (unsigned)(lr ? (lr->freq_khz / 1000) : 915));
        snprintf(v2, sizeof(v2), "%u", (unsigned)(lr ? lr->node_count : 0));
        if (lr && !lr->hw_present) snprintf(v0, sizeof(v0), "N/A");
        snprintf(l0, sizeof(l0), "MODE"); snprintf(l1, sizeof(l1), "MHZ"); snprintf(l2, sizeof(l2), "NODES");
        c0 = (lr && lr->hw_present) ? OB_EMERALD : OB_DIM; c1 = OB_TEXT; c2 = OB_GOLD;
    } else {
        /* BIG 64x64 faceted DJ-Anubis brand logo on System card! */
        spr = &spr_icon_anubis_lg;
        sub = "WEB DECK // DISPLAY // SD";
        cta = "OPEN SYSTEM";
        snprintf(v0, sizeof(v0), "%s", (rf && rf->ap_running) ? "ON" : "OFF");
        snprintf(v1, sizeof(v1), "%u%%", (unsigned)g_cfg.brightness);
        snprintf(v2, sizeof(v2), "%s", (rf && rf->sd_mounted) ? "OK" : "NONE");
        snprintf(l0, sizeof(l0), "WEB AP"); snprintf(l1, sizeof(l1), "BRIGHT"); snprintf(l2, sizeof(l2), "SD");
        c0 = (rf && rf->ap_running) ? OB_EMERALD : OB_CRIMSON;
        c1 = OB_GOLD; c2 = OB_CYAN;
    }

    /* Sharp reticle bezel around 64x64 medallion */
    draw_cyber_box(cx + 10, cy + 12, 68, 68, OB_INSET, OB_BDR_DIM, acc, 7);
    gfx_blit_a4(cx + 12, cy + 14, spr->w, spr->h, spr->rgb565, spr->alpha4);

    /* Bold Cyberpunk Title with subtle colored drop shadow */
    gfx_rtext(cx + 87, cy + 21, pillar_title(s_pil), acc, RFONT_LG);
    gfx_rtext(cx + 86, cy + 20, pillar_title(s_pil), OB_TEXT, RFONT_LG);
    gfx_rtext(cx + 86, cy + 48, sub, OB_MUTED, RFONT_SM);
    gfx_hline(cx + 86, cy + 66, cw - 98, OB_BDR);

    /* 3 Pure-black sharp cyber telemetry boxes */
    int py = cy + 88, ph = 44;
    int pw = (cw - 24 - 12) / 3;
    const char *vs[3] = { v0, v1, v2 };
    const char *ls[3] = { l0, l1, l2 };
    uint16_t    cs[3] = { c0, c1, c2 };
    for (int i = 0; i < 3; i++) {
        int px = cx + 12 + i * (pw + 6);
        draw_cyber_box(px, py, pw, ph, OB_INSET, OB_BDR_DIM, cs[i], 5);
        gfx_rtext_center(px + pw / 2, py + 6, vs[i], cs[i], RFONT_MD);
        gfx_rtext_center(px + pw / 2, py + 26, ls[i], OB_MUTED, RFONT_SM);
    }

    /* High-pop solid neon CTA bar */
    ob_fill(cx + 12, cy + ch - 38, cw - 24, 28, acc);
    ob_rect(cx + 10, cy + ch - 40, cw - 20, 32, OB_CRIMSON);
    gfx_rtext_center(SCREEN_W / 2, cy + ch - 31, cta, OB_BG, RFONT_MD);

    draw_page_dots(PIL_COUNT, s_pil, acc);
}

/* =========================================================================
 * LEVEL 2: TOOL CAROUSEL (Inside Selected Pillar)
 * ========================================================================= */
static void get_tool_meta(int pil, int tool, const char **name, const char **desc)
{
    static const char *b_n[] = { "SURVEILLANCE", "WI-FI IDS", "DRONE // RF", "TRIPWIRE",
                                 "HOME GUARD", "WATCH MODE", "ZIGBEE SCAN" };
    static const char *b_d[] = {
        "AirTag, Flock LPR, Axon & Meta Glasses",
        "Deauth flood & Evil Twin attack watch",
        "FAA Remote ID drones & RF watch",
        "Wi-Fi CSI room motion tripwire sensor",
        "Warns when your own Wi-Fi changes",
        "Alerts when a chosen device goes missing",
        "Zigbee & Thread networks + channel energy"
    };
    static const char *r_n[] = { "WI-FI RECON", "PROBE OSINT", "LAB BEACON", "SECURITY CHECK" };
    static const char *r_d[] = {
        "Live AP scanner + security grading",
        "Client probe requests & saved SSIDs",
        "Authorized OBSIDIA-LAB IDS test beacon",
        "Every network graded A to F, weakest first"
    };
    static const char *a_n[] = { "TRACK ID", "BPM // PITCH", "CAMELOT // KEYS", "SOUNDCHECK RTA" };
    static const char *a_d[] = {
        "1-tap TrackID clip (.wav) & setlist log",
        "Live BPM, Tap-Tempo & CDJ Pitch % calc",
        "Camelot mix moves & glowing piano scales",
        "12-band RTA, Low/Mid/High & Booth dB SPL"
    };
    static const char *l_n[] = { "MESH CHAT", "NODES // RF" };
    static const char *l_d[] = {
        "Dual Meshtastic + MeshCore live feed",
        "Nearby LoRa nodes, RSSI & 915MHz floor"
    };
    if (pil == PIL_BLUE)  { *name = b_n[tool % 7]; *desc = b_d[tool % 7]; return; }
    if (pil == PIL_RED)   { *name = r_n[tool % 4]; *desc = r_d[tool % 4]; return; }
    if (pil == PIL_AUDIO) { *name = a_n[tool % 4]; *desc = a_d[tool % 4]; return; }
    if (pil == PIL_LORA)  { *name = l_n[tool % 2]; *desc = l_d[tool % 2]; return; }
    *name = "SYSTEM"; *desc = "Web Deck AP, Brightness & SD Card";
}

static void draw_tool_carousel(const rf_state_t *rf, const lora_state_t *lr)
{
    uint16_t acc = pillar_accent(s_pil);
    int n = tool_count_for(s_pil);
    if (s_tool >= n) s_tool = 0;

    draw_top_bar(rf, lr, pillar_title(s_pil), true, acc);

    draw_cyber_box(-12, 48, 26, 156, OB_SURF, OB_BDR_DIM, OB_CRIMSON, 4);
    draw_cyber_box(SCREEN_W - 14, 48, 26, 156, OB_SURF, OB_BDR_DIM, OB_CRIMSON, 4);
    gfx_rtext(3, 118, "<", OB_CRIMSON, RFONT_MD);
    gfx_rtext(SCREEN_W - 11, 118, ">", OB_CRIMSON, RFONT_MD);

    int cx = 20, cy = 34, cw = SCREEN_W - 40, ch = 182;
    draw_cyber_box(cx, cy, cw, ch, OB_SURF, gfx_blend(OB_BDR, acc, 140), acc, 14);
    ob_fill(cx + 18, cy, cw - 36, 3, acc);

    const char *tname = "", *tdesc = "";
    get_tool_meta(s_pil, s_tool, &tname, &tdesc);

    char cnt[32];
    snprintf(cnt, sizeof(cnt), "0%d / 0%d", s_tool + 1, n);
    draw_cyber_box(cx + cw - 60, cy + 12, 48, 18, OB_INSET, acc, acc, 4);
    gfx_rtext_center(cx + cw - 36, cy + 15, cnt, acc, RFONT_SM);

    const obsidia_sprite_t *spr = (s_pil == PIL_BLUE) ? &spr_icon_blue :
                                  (s_pil == PIL_RED)  ? &spr_icon_red  :
                                  (s_pil == PIL_AUDIO)? &spr_icon_music: &spr_icon_lora;
    draw_cyber_box(cx + 12, cy + 14, 68, 68, OB_INSET, OB_BDR_DIM, acc, 7);
    gfx_blit_a4(cx + 14, cy + 16, spr->w, spr->h, spr->rgb565, spr->alpha4);

    gfx_rtext(cx + 89, cy + 39, tname, acc, RFONT_LG);
    gfx_rtext(cx + 88, cy + 38, tname, OB_TEXT, RFONT_LG);
    gfx_rtext(cx + 14, cy + 96, tdesc, OB_MUTED, RFONT_SM);
    gfx_hline(cx + 14, cy + 116, cw - 28, OB_BDR);

    /* Vivid launch bar */
    ob_fill(cx + 14, cy + ch - 40, cw - 28, 28, acc);
    ob_rect(cx + 12, cy + ch - 42, cw - 24, 32, OB_CRIMSON);
    gfx_rtext_center(SCREEN_W / 2, cy + ch - 33, "EXECUTE MODULE", OB_BG, RFONT_MD);

    draw_page_dots(n, s_tool, acc);
}

/* =========================================================================
 * LEVEL 3: ACTIVE FULL-SCREEN HACKER TOOLS
 * ========================================================================= */
/* ---- shared helpers for list screens --------------------------------------- */
static int clamp_scroll(int total, int visible)
{
    int max = total - visible;
    if (max < 0) max = 0;
    if (s_scroll > max) s_scroll = max;
    if (s_scroll < 0) s_scroll = 0;
    return s_scroll;
}

static void draw_scrollbar(int x, int y, int h, int total, int visible, int off, uint16_t col)
{
    if (total <= visible) return;
    ob_fill(x, y, 3, h, OB_BDR_DIM);
    int th = (h * visible) / total;
    if (th < 10) th = 10;
    int ty = y + ((h - th) * off) / (total - visible);
    ob_fill(x, ty, 3, th, col);
}

static void fmt_age(char *out, size_t n, uint32_t sec)
{
    if (sec < 60)        snprintf(out, n, "%lus", (unsigned long)sec);
    else if (sec < 3600) snprintf(out, n, "%lum", (unsigned long)(sec / 60));
    else                 snprintf(out, n, "%luh", (unsigned long)(sec / 3600));
}

/* Copy `src` into `dst`, cutting with "..." so it fits in max_w pixels. */
static void fit_text(char *dst, size_t n, const char *src, int max_w, gfx_rfont_t font)
{
    snprintf(dst, n, "%s", src);
    if (gfx_rtext_w(dst, font) <= max_w) return;
    size_t len = strlen(dst);
    while (len > 0) {
        dst[--len] = '\0';
        char tmp[160];
        snprintf(tmp, sizeof(tmp), "%s...", dst);
        if (gfx_rtext_w(tmp, font) <= max_w) { snprintf(dst, n, "%s", tmp); return; }
    }
}

static int ble_priority(const rf_ble_t *b)
{
    int p = b->rssi + 128;
    if (b->kind != BLE_GENERIC) p += 1000;
    if (b->is_shadow) p += 500;
    return p;
}

/* Fill idx[] with live BLE slots, most suspicious first; optional kind filter (-1 = any) */
static int sorted_ble(const rf_state_t *rf, int idx[RF_MAX_BLE], int only_kind)
{
    int n = 0;
    if (!rf) return 0;
    for (int i = 0; i < RF_MAX_BLE; i++) {
        if (rf->ble[i].seen == 0 || rf->ble[i].last_ms == 0) continue;
        if (only_kind >= 0 && (int)rf->ble[i].kind != only_kind) continue;
        int p = ble_priority(&rf->ble[i]);
        int j = n++;
        while (j > 0 && ble_priority(&rf->ble[idx[j - 1]]) < p) { idx[j] = idx[j - 1]; j--; }
        idx[j] = i;
    }
    return n;
}

static void ble_tag(const rf_ble_t *b, const char **tag, uint16_t *col)
{
    *col = OB_CYAN; *tag = "BLE";
    switch (b->kind) {
    case BLE_AIRTAG:       *col = OB_CRIMSON; *tag = b->is_shadow ? "SHADOW" : b->away ? "AWAY TAG" : "FIND MY"; break;
    case BLE_FLOCK:        *col = OB_AMBER;   *tag = b->via ? "FLOCK WIFI" : "FLOCK LPR"; break;
    case BLE_CAM_MAYBE:    *col = OB_GOLD;    *tag = "MAYBE CAM"; break;
    case BLE_AXON:         *col = OB_CYAN;    *tag = "AXON CAM"; break;
    case BLE_META_GLASSES: *col = OB_VIOLET;  *tag = "META RB"; break;
    case BLE_DRONE_RID:    *col = OB_EMERALD; *tag = "DRONE RID"; break;
    case BLE_FLIPPER:      *col = OB_VIOLET;  *tag = "FLIPPER"; break;
    case BLE_SMARTTAG:
    case BLE_TILE:
    case BLE_FMDN:
    case BLE_TAG_OTHER:    *col = b->is_shadow ? OB_CRIMSON : OB_AMBER;
                           *tag = b->is_shadow ? "SHADOW" : b->away ? "AWAY TAG" : "TRACKER"; break;
    default: break;
    }
}

/* Maker name for a public address, else NULL */
static const char *ble_maker(const rf_ble_t *b)
{
    if (b->rand_addr) return NULL;
    return b->via ? oui_maker_radio(b->mac) : oui_maker(b->mac);
}

/* ---- Signal Finder targets: the rows a list screen shows (filled while drawing) ---- */
typedef struct { uint8_t mac[6]; bool is_ap; uint8_t ch; char label[33]; } find_row_t;
#define FIND_ROWS 6
static find_row_t s_rows[FIND_ROWS];
static int s_rows_n = 0, s_rows_y0 = 0, s_rows_h = 0;

static void rows_reset(int y0, int h) { s_rows_n = 0; s_rows_y0 = y0; s_rows_h = h; }
static void rows_add(const uint8_t *mac, bool is_ap, uint8_t ch, const char *label)
{
    if (s_rows_n >= FIND_ROWS) return;
    find_row_t *r = &s_rows[s_rows_n++];
    memcpy(r->mac, mac, 6);
    r->is_ap = is_ap;
    r->ch = ch;
    snprintf(r->label, sizeof(r->label), "%s", label && label[0] ? label : "TARGET");
}

static void draw_ble_row(int y, const rf_ble_t *b, bool sel)
{
    const char *tag; uint16_t col;
    ble_tag(b, &tag, &col);
    draw_cyber_box(8, y, SCREEN_W - 20, 40, OB_SURF, sel ? OB_MUTED : OB_BDR_DIM, col, 6);
    ob_fill(8, y + 4, 3, 32, col);
    gfx_rtext(18, y + 4, b->label[0] ? b->label : "BLE TARGET", OB_TEXT, RFONT_MD);
    char who[24], mstr[56], fitted[56];
    const char *mk = ble_maker(b);
    if (mk) snprintf(who, sizeof(who), "%s", mk);
    else snprintf(who, sizeof(who), "%02X:%02X:%02X", b->mac[3], b->mac[4], b->mac[5]);
    snprintf(mstr, sizeof(mstr), "[%s] %s  x%lu", tag, who, (unsigned long)b->seen);
    fit_text(fitted, sizeof(fitted), mstr, SCREEN_W - 140, RFONT_SM);
    gfx_rtext(18, y + 23, fitted, col, RFONT_SM);
    char rbuf[16];
    snprintf(rbuf, sizeof(rbuf), "%d dBm", (int)b->rssi);
    gfx_rtext_right(SCREEN_W - 20, y + 5, rbuf, col, RFONT_SM);
    int pct = (b->rssi + 100) * 100 / 60;
    if (pct < 12) pct = 12;
    if (pct > 100) pct = 100;
    draw_led_bar(SCREEN_W - 108, y + 23, 88, 9, pct, col);
    rows_add(b->mac, b->via != 0, 0, b->label);
}

/* =========================================================================
 * LEVEL 3: ACTIVE FULL-SCREEN TOOLS
 * ========================================================================= */
static void draw_surveillance(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SURVEILLANCE", true, OB_CYAN);

    int alerts = rf ? (rf->ble_trackers + rf->ble_drones) : 0;
    uint16_t bcol = (alerts > 0) ? OB_CRIMSON : OB_CYAN;
    draw_cyber_box(8, 31, SCREEN_W - 16, 24, OB_SURF2, bcol, bcol, 6);
    ob_fill(16, 38, 8, 10, bcol);
    char banner[64];
    snprintf(banner, sizeof(banner), "WATCHLIST: %d  //  LIVE: %u  //  OK = FIND",
             alerts, (unsigned)(rf ? rf->ble_total : 0));
    gfx_rtext(30, 37, banner, OB_TEXT, RFONT_SM);

    int idx[RF_MAX_BLE];
    int n = sorted_ble(rf, idx, -1);
    const int vis = 4;
    int off = clamp_scroll(n, vis);
    rows_reset(60, 44);
    for (int r = 0; r < vis && off + r < n; r++) draw_ble_row(60 + r * 44, &rf->ble[idx[off + r]], r == 0);
    draw_scrollbar(SCREEN_W - 8, 60, 172, n, vis, off, OB_CYAN);

    if (n == 0) {
        draw_cyber_box(16, 94, SCREEN_W - 32, 76, OB_SURF, OB_BDR, OB_CYAN, 10);
        gfx_rtext_center(SCREEN_W / 2, 112, "SCANNING BLE SPECTRUM...", OB_CYAN, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 136, "AIRTAG // FLOCK // AXON // META // TILE", OB_MUTED, RFONT_SM);
    }
}

/* Great-circle distance (m) and initial bearing (deg) */
static double geo_dist(double la1, double lo1, double la2, double lo2)
{
    const double r = 0.017453292519943295;
    double a = sin((la2 - la1) * r / 2), b = sin((lo2 - lo1) * r / 2);
    double h = a * a + cos(la1 * r) * cos(la2 * r) * b * b;
    return 12742000.0 * asin(sqrt(h < 1 ? h : 1));
}
static const char *geo_compass(double la1, double lo1, double la2, double lo2)
{
    const double r = 0.017453292519943295;
    double y = sin((lo2 - lo1) * r) * cos(la2 * r);
    double x = cos(la1 * r) * sin(la2 * r) - sin(la1 * r) * cos(la2 * r) * cos((lo2 - lo1) * r);
    double d = atan2(y, x) / r;
    if (d < 0) d += 360;
    static const char *names[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    return names[(int)(d / 45 + 0.5) & 7];
}

static int drone_priority(const rd_drone_t *d) { return d->rssi + 128 + (d->emergency ? 1000 : 0) + (d->airborne ? 200 : 0); }

static int sorted_drones(const rf_state_t *rf, int idx[RF_MAX_DRONES])
{
    int n = 0;
    if (!rf) return 0;
    for (int i = 0; i < RF_MAX_DRONES; i++) {
        if (!rf->drones[i].last_ms) continue;
        int p = drone_priority(&rf->drones[i]);
        int j = n++;
        while (j > 0 && drone_priority(&rf->drones[idx[j - 1]]) < p) { idx[j] = idx[j - 1]; j--; }
        idx[j] = i;
    }
    return n;
}

static void draw_drone_card(int y, const rd_drone_t *d, bool sel)
{
    uint16_t col = d->emergency ? OB_CRIMSON : d->faulty ? OB_AMBER : OB_EMERALD;
    draw_cyber_box(8, y, SCREEN_W - 20, 56, d->emergency ? OB_SURF2 : OB_SURF, sel ? OB_MUTED : OB_BDR_DIM, col, 6);
    ob_fill(8, y + 4, 3, 48, col);

    char title[40], fitted[64];
    if (d->id[0]) snprintf(title, sizeof(title), "%s", d->id);
    else snprintf(title, sizeof(title), "DRONE %02X:%02X:%02X", d->mac[3], d->mac[4], d->mac[5]);
    fit_text(fitted, sizeof(fitted), title, SCREEN_W - 120, RFONT_MD);
    gfx_rtext(18, y + 4, fitted, OB_TEXT, RFONT_MD);

    const char *st = d->emergency ? "EMERGENCY" : d->faulty ? "RID FAULT" : d->airborne ? "AIRBORNE" : "GROUND";
    int bw = gfx_rtext_w(st, RFONT_SM) + 12;
    draw_cyber_box(SCREEN_W - 20 - bw - 6, y + 5, bw, 17, d->emergency ? OB_CRIMSON : OB_INSET, col, col, 3);
    gfx_rtext_center(SCREEN_W - 26 - bw / 2, y + 7, st, d->emergency ? OB_BG : col, RFONT_SM);

    char l2[80], a1[14], a2[14], sp[14];
    if (isnan(d->alt)) snprintf(a1, sizeof(a1), "--"); else snprintf(a1, sizeof(a1), "%dm", (int)lroundf(d->alt));
    if (isnan(d->height)) snprintf(a2, sizeof(a2), "--"); else snprintf(a2, sizeof(a2), "%dm", (int)lroundf(d->height));
    if (isnan(d->speed)) snprintf(sp, sizeof(sp), "--"); else snprintf(sp, sizeof(sp), "%.1fm/s", (double)d->speed);
    snprintf(l2, sizeof(l2), "ALT %s  //  HGT %s  //  %s  //  %ddBm", a1, a2, sp, (int)d->rssi);
    fit_text(fitted, sizeof(fitted), l2, SCREEN_W - 40, RFONT_SM);
    gfx_rtext(18, y + 23, fitted, OB_MUTED, RFONT_SM);

    char l3[80];
    if (d->located && d->pilot) {
        double m = geo_dist(d->lat, d->lon, d->pilot_lat, d->pilot_lon);
        const char *dir = geo_compass(d->lat, d->lon, d->pilot_lat, d->pilot_lon);
        if (m >= 1000) snprintf(l3, sizeof(l3), "PILOT %.1fkm %s", m / 1000.0, dir);
        else snprintf(l3, sizeof(l3), "PILOT %dm %s", (int)m, dir);
    } else if (d->located) {
        snprintf(l3, sizeof(l3), "%.5f, %.5f", d->lat, d->lon);
    } else {
        snprintf(l3, sizeof(l3), "NO POSITION YET");
    }
    if (d->text[0]) {
        size_t k = strlen(l3);
        snprintf(l3 + k, sizeof(l3) - k, "  //  \"%s\"", d->text);
    }
    fit_text(fitted, sizeof(fitted), l3, SCREEN_W - 40, RFONT_SM);
    gfx_rtext(18, y + 38, fitted, d->emergency ? OB_RED_GLOW : col, RFONT_SM);
    rows_add(d->mac, d->via != 0, 0, d->id[0] ? d->id : "DRONE");
}

static void draw_drone_rf(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "DRONE // RF", true, OB_CYAN);

    int idx[RF_MAX_DRONES];
    int n = sorted_drones(rf, idx);
    bool jam = rf && rf->jam_channels >= 6;
    bool emg = n > 0 && rf->drones[idx[0]].emergency;
    uint16_t hc = (jam || emg) ? OB_CRIMSON : (n > 0 ? OB_EMERALD : OB_CYAN);
    draw_cyber_box(8, 31, SCREEN_W - 16, 24, OB_SURF2, hc, hc, 6);
    char hdr[56];
    snprintf(hdr, sizeof(hdr), "REMOTE ID: %d  //  RF ACT: %u%%  //  JAM: %u",
             n, (unsigned)(rf ? rf->rf_activity : 0), (unsigned)(rf ? rf->jam_channels : 0));
    gfx_rtext_center(SCREEN_W / 2, 37, hdr, OB_TEXT, RFONT_SM);

    const int vis = 2;
    int off = clamp_scroll(n, vis);
    rows_reset(60, 58);
    for (int r = 0; r < vis && off + r < n; r++) draw_drone_card(60 + r * 58, &rf->drones[idx[off + r]], r == 0);
    draw_scrollbar(SCREEN_W - 8, 60, 114, n, vis, off, OB_EMERALD);
    if (n == 0) {
        draw_cyber_box(8, 60, SCREEN_W - 16, 114, OB_SURF, OB_BDR_DIM, OB_EMERALD, 8);
        gfx_rtext_center(SCREEN_W / 2, 84, "NO REMOTE ID BROADCASTS", OB_EMERALD, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 108, "ASTM F3411 OVER BLUETOOTH + WI-FI", OB_MUTED, RFONT_SM);
        gfx_rtext_center(SCREEN_W / 2, 126, "SERIAL, HEIGHT, SPEED, PILOT + EMERGENCY", OB_MUTED, RFONT_SM);
    }

    /* 2.4 GHz occupancy strip (Wi-Fi energy + 802.15.4 ED on C5 boards) */
    draw_cyber_box(8, 178, SCREEN_W - 16, 54, OB_SURF, OB_BDR, jam ? OB_CRIMSON : OB_CYAN, 8);
    gfx_rtext(18, 182, "2.4 GHZ OCCUPANCY", OB_MUTED, RFONT_SM);
    for (int i = 0; i < RF_SPEC_2G_BINS; i++) {
        int val = rf ? rf->spec_2g[i] : 0;
        int bh = (val * 30) / 100;
        if (bh < 3) bh = 3;
        int bx = 150 + i * 12;
        uint16_t bc = (val > 70) ? OB_CRIMSON : (val > 40) ? OB_GOLD : OB_CYAN;
        ob_fill(bx, 226 - bh, 8, bh, bc);
    }
}

static void draw_wifi_ids(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "WI-FI IDS", true, OB_CYAN);
    bool fake = rf && rf->fake_aps > 0;
    bool alert = rf && (rf->deauth_pps > 0 || rf->twin_anom > 0 || fake);
    uint16_t col = alert ? OB_CRIMSON : OB_EMERALD;
    draw_cyber_box(8, 32, SCREEN_W - 16, 46, OB_SURF2, col, col, 8);
    gfx_rtext(18, 38, alert ? "!! ATTACK DETECTED !!" : "AIRSPACE NOMINAL", col, RFONT_MD);
    char sub[64];
    if (rf && rf->twin_anom > 0 && rf->flagged_ssid[0]) {
        snprintf(sub, sizeof(sub), "EVIL TWIN: %.20s  //  DEAUTH %u/s", rf->flagged_ssid, (unsigned)rf->deauth_pps);
    } else {
        snprintf(sub, sizeof(sub), "DEAUTH: %u/s (%lu)  //  TWINS: %u",
                 (unsigned)(rf ? rf->deauth_pps : 0),
                 (unsigned long)(rf ? rf->deauth_total : 0),
                 (unsigned)(rf ? rf->twin_anom : 0));
    }
    gfx_rtext(18, 58, sub, OB_MUTED, RFONT_SM);

    /* Fake AP watch: one radio answering to many names ("Pineapple" / karma) */
    uint16_t fc = fake ? OB_CRIMSON : OB_BDR;
    draw_cyber_box(8, 84, SCREEN_W - 16, 42, fake ? OB_SURF2 : OB_SURF, fc, fake ? OB_CRIMSON : OB_CYAN, 6);
    rows_reset(84, 42);
    if (fake) {
        const rf_fake_t *f = &rf->fakes[0];
        for (int i = 1; i < RF_MAX_FAKES; i++) if (rf->fakes[i].last_ms > f->last_ms) f = &rf->fakes[i];
        char l1[48], l2[64], fitted[64];
        snprintf(l1, sizeof(l1), "FAKE AP: %u NAMES  //  CH%u  //  %ddBm", (unsigned)f->names, (unsigned)f->channel, (int)f->rssi);
        gfx_rtext(18, 89, l1, OB_RED_GLOW, RFONT_SM);
        snprintf(l2, sizeof(l2), "%02X:%02X:%02X  \"%s\", \"%s\"...", f->mac[3], f->mac[4], f->mac[5], f->name[0], f->name[1]);
        fit_text(fitted, sizeof(fitted), l2, SCREEN_W - 40, RFONT_SM);
        gfx_rtext(18, 106, fitted, OB_TEXT, RFONT_SM);
        rows_add(f->mac, true, f->channel, f->name[0]);
    } else {
        gfx_rtext(18, 89, "FAKE AP WATCH: CLEAR", OB_EMERALD, RFONT_SM);
        gfx_rtext(18, 106, "FLAGS ONE RADIO USING 3+ NETWORK NAMES", OB_MUTED, RFONT_SM);
    }

    /* Deauth watch: who is being kicked off, where and why (HexDeck Deauth Alarm) */
    bool likely = rf && rf->deauth_10s >= 10;
    uint16_t dc = likely ? OB_CRIMSON : (rf && rf->deauth_10s) ? OB_GOLD : OB_CYAN;
    draw_cyber_box(8, 132, SCREEN_W - 16, 100, OB_SURF, likely ? OB_CRIMSON : OB_BDR, dc, 10);
    char dl[64];
    snprintf(dl, sizeof(dl), "DEAUTH WATCH  //  LAST 10 S: %u", (unsigned)(rf ? rf->deauth_10s : 0));
    gfx_rtext(18, 137, dl, dc, RFONT_SM);
    if (likely) gfx_rtext_right(SCREEN_W - 18, 137, "LIKELY ATTACK", OB_CRIMSON, RFONT_SM);
    /* per-second trace, oldest left */
    int peak = 4;
    if (rf) for (int i = 0; i < RF_DEAUTH_HIST; i++) if (rf->deauth_hist[i] > peak) peak = rf->deauth_hist[i];
    for (int i = 0; i < RF_DEAUTH_HIST; i++) {
        int v = rf ? rf->deauth_hist[i] : 0;
        int bh = v ? 2 + (v * 30) / peak : 1;
        int bx = 18 + i * ((SCREEN_W - 36) / RF_DEAUTH_HIST);
        ob_fill(bx, 186 - bh, (SCREEN_W - 36) / RF_DEAUTH_HIST - 2, bh, v >= 5 ? OB_CRIMSON : v ? OB_GOLD : OB_BDR_DIM);
    }
    const rf_kick_t *k = (rf && rf->kicks[0].ms) ? &rf->kicks[0] : NULL;
    if (k) {
        const char *net = NULL;
        for (int i = 0; i < RF_MAX_APS; i++)
            if (rf->aps[i].last_ms && rf->aps[i].ssid[0] && !memcmp(rf->aps[i].bssid, k->bssid, 6)) { net = rf->aps[i].ssid; break; }
        char who[40], l1[80], l2[80], fitted[80];
        if (net) snprintf(who, sizeof(who), "%s", net);
        else snprintf(who, sizeof(who), "%02X:%02X:%02X:%02X:%02X:%02X", k->bssid[0], k->bssid[1], k->bssid[2], k->bssid[3], k->bssid[4], k->bssid[5]);
        bool bcast = (k->to[0] & k->to[1] & k->to[2] & k->to[3] & k->to[4] & k->to[5]) == 0xFF;
        char tgt[24];
        if (bcast) snprintf(tgt, sizeof(tgt), "EVERYONE");
        else snprintf(tgt, sizeof(tgt), "%02X:%02X:%02X:%02X", k->to[2], k->to[3], k->to[4], k->to[5]);
        snprintf(l1, sizeof(l1), "%s %s -> %s", k->disassoc ? "DISASSOC" : "DEAUTH", who, tgt);
        fit_text(fitted, sizeof(fitted), l1, SCREEN_W - 40, RFONT_SM);
        gfx_rtext(18, 192, fitted, OB_TEXT, RFONT_SM);
        snprintf(l2, sizeof(l2), "CH %u  //  %d dBm  //  REASON %u %s", (unsigned)k->channel, (int)k->rssi,
                 (unsigned)k->reason, rd_reason_text(k->reason));
        fit_text(fitted, sizeof(fitted), l2, SCREEN_W - 40, RFONT_SM);
        gfx_rtext(18, 210, fitted, OB_MUTED, RFONT_SM);
    } else {
        gfx_rtext(18, 192, "NO DEAUTH FRAMES HEARD YET", OB_EMERALD, RFONT_SM);
        gfx_rtext(18, 210, "LISTENS ONLY. 10+ IN 10 S READS LIKELY ATTACK", OB_MUTED, RFONT_SM);
    }
}

static void draw_csi_tripwire(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "CSI TRIPWIRE", true, OB_CYAN);
    bool armed = rf && rf->csi_armed;
    bool breach = rf && rf->csi_breach;
    uint16_t col = breach ? OB_CRIMSON : armed ? OB_EMERALD : OB_GOLD;

    draw_cyber_box(8, 32, SCREEN_W - 16, 38, OB_SURF2, col, col, 8);
    const char *st = breach ? "!! MOTION BREACH !!" : (armed && rf->csi_arm_sec > 0) ? "ARMING..." :
                     armed ? "TRIPWIRE ARMED" : "STANDBY";
    gfx_rtext(18, 43, st, col, RFONT_MD);
    ob_fill(SCREEN_W - 90, 38, 74, 26, col);
    gfx_rtext_center(SCREEN_W - 53, 45, armed ? "DISARM" : "ARM", OB_BG, RFONT_SM);

    draw_cyber_box(8, 78, SCREEN_W - 16, 152, OB_SURF, OB_BDR, col, 10);
    char cap[64];
    snprintf(cap, sizeof(cap), "CSI MOTION %u  //  THRESH %u  //  BREACHES %u",
             (unsigned)(rf ? rf->csi_motion : 0), (unsigned)(rf ? rf->csi_thresh : 0),
             (unsigned)(rf ? rf->csi_breaches : 0));
    gfx_rtext(18, 88, (rf && !rf->csi_active) ? "CSI UNAVAILABLE IN WEB AP MODE" : cap, OB_MUTED, RFONT_SM);
    if (rf) {
        int ty = 216 - (rf->csi_thresh * 98) / 100;
        for (int x = 18; x < SCREEN_W - 18; x += 6) gfx_hline(x, ty, 3, OB_AMBER);
        for (int i = 1; i < RF_CSI_WAVE_LEN; i++) {
            int x0 = 18 + ((i - 1) * (SCREEN_W - 36)) / RF_CSI_WAVE_LEN;
            int x1 = 18 + (i * (SCREEN_W - 36)) / RF_CSI_WAVE_LEN;
            int y0 = 216 - (rf->csi_wave[i - 1] * 98) / 100;
            int y1 = 216 - (rf->csi_wave[i] * 98) / 100;
            gfx_thick_line(x0, y0, x1, y1, col);
        }
    }
}

static int sorted_aps(const rf_state_t *rf, int idx[RF_MAX_APS])
{
    int n = 0;
    if (!rf) return 0;
    for (int i = 0; i < RF_MAX_APS; i++) {
        if (rf->aps[i].last_ms == 0) continue;
        int j = n++;
        while (j > 0 && rf->aps[idx[j - 1]].rssi < rf->aps[i].rssi) { idx[j] = idx[j - 1]; j--; }
        idx[j] = i;
    }
    return n;
}

static void draw_wifi_recon(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "WI-FI RECON", true, OB_CRIMSON);
    int idx[RF_MAX_APS];
    int n = sorted_aps(rf, idx);
    const int vis = 5;
    int off = clamp_scroll(n, vis);
    rows_reset(32, 41);
    for (int r = 0; r < vis && off + r < n; r++) {
        const rf_ap_t *a = &rf->aps[idx[off + r]];
        int y = 32 + r * 41;
        const char *g = (a->auth_lvl == 0) ? "OPEN" : (a->auth_lvl == 1) ? "WEP" : (a->auth_lvl == 3) ? "WPA3" : "WPA2";
        uint16_t gc = (a->auth_lvl <= 1) ? OB_CRIMSON : (a->auth_lvl == 3) ? OB_EMERALD : OB_GOLD;
        if (a->flag_twin) gc = OB_CRIMSON;
        draw_cyber_box(8, y, SCREEN_W - 20, 37, OB_SURF, OB_BDR_DIM, gc, 5);
        ob_fill(8, y + 4, 3, 29, gc);
        char ss[40];
        fit_text(ss, sizeof(ss), a->ssid[0] ? a->ssid : "<hidden>", SCREEN_W - 100, RFONT_MD);
        gfx_rtext(18, y + 4, ss, a->ssid[0] ? OB_TEXT : OB_MUTED, RFONT_MD);
        char who[24], meta[72], fitted[72];
        const char *mk = oui_maker_radio(a->bssid);
        if (mk) snprintf(who, sizeof(who), "%s", mk);
        else snprintf(who, sizeof(who), "%02X:%02X:%02X", a->bssid[3], a->bssid[4], a->bssid[5]);
        snprintf(meta, sizeof(meta), "CH%02u%s // %ddBm // %s%s%s%s",
                 (unsigned)a->channel, a->band ? " 5G" : "", (int)a->rssi, who,
                 a->is_wifi6 ? " // AX" : "", a->wps ? " // WPS" : "", a->flag_twin ? " // TWIN!" : "");
        fit_text(fitted, sizeof(fitted), meta, SCREEN_W - 96, RFONT_SM);
        gfx_rtext(18, y + 21, fitted, a->flag_twin ? OB_CRIMSON : OB_MUTED, RFONT_SM);
        if (r == 0) ob_rect(8, y, SCREEN_W - 20, 37, OB_MUTED);
        rows_add(a->bssid, true, a->channel, a->ssid[0] ? a->ssid : "<hidden>");
        draw_cyber_box(SCREEN_W - 68, y + 8, 48, 20, OB_INSET, gc, gc, 4);
        gfx_rtext_center(SCREEN_W - 44, y + 12, g, gc, RFONT_SM);
    }
    draw_scrollbar(SCREEN_W - 8, 32, 200, n, vis, off, OB_CRIMSON);
    if (n == 0) {
        gfx_rtext_center(SCREEN_W / 2, 120, "SWEEPING WI-FI CHANNELS...", OB_CRIMSON, RFONT_MD);
    }
}

/* ---- Signal Finder: walk toward one AP or Bluetooth device ---- */
#define FIND_HIST 60
static bool       s_find = false;
static find_row_t s_find_t;
static int8_t     s_fh[FIND_HIST];
static int        s_fh_n = 0;
static int8_t     s_fbest = -127;
static uint32_t   s_f_hits = 0;

static void find_open(const find_row_t *r)
{
    s_find = true;
    s_find_t = *r;
    s_fh_n = 0;
    s_fbest = -127;
    s_f_hits = 0;
    rf_scales_set_focus(r->mac, r->is_ap, r->ch);
}

static void find_close(void)
{
    if (!s_find) return;
    s_find = false;
    rf_scales_clear_focus();
}

/* Called once per frame (not per band): take a new reading when one arrived */
static void find_sample(const rf_state_t *rf)
{
    if (!s_find || !rf || !rf->focus_on || rf->focus_hits == s_f_hits) return;
    s_f_hits = rf->focus_hits;
    if (s_fh_n == FIND_HIST) { memmove(s_fh, s_fh + 1, FIND_HIST - 1); s_fh_n--; }
    s_fh[s_fh_n++] = rf->focus_rssi;
    if (rf->focus_rssi > s_fbest) s_fbest = rf->focus_rssi;
}

static int find_avg(int from, int count)
{
    int sum = 0, n = 0;
    for (int i = from; i < from + count && i < s_fh_n; i++) if (i >= 0) { sum += s_fh[i]; n++; }
    return n ? sum / n : -127;
}

/* ---- Watch Mode: rescan every 30 s, alert after 3 misses in a row ---- */
#define WATCH_MS     30000U
#define WATCH_MISSES 3
static bool       s_w_on = false, s_w_paused = false, s_w_alert = false;
static find_row_t s_w_t;
static uint32_t   s_w_checks = 0, s_w_miss = 0, s_w_chg = 0, s_w_next = 0, s_w_last_check = 0;
static int8_t     s_w_rssi = -127;
static uint32_t   s_w_seen = 0;           /* ms the target was last heard, 0 = never */
static uint8_t    s_w_ch = 0;

static bool watching(const uint8_t mac[6]) { return s_w_on && !memcmp(s_w_t.mac, mac, 6); }

static void watch_start(const find_row_t *t, uint32_t now_ms)
{
    s_w_on = true; s_w_paused = false; s_w_alert = false;
    s_w_t = *t;
    s_w_checks = s_w_miss = s_w_chg = 0;
    s_w_rssi = -127; s_w_seen = 0; s_w_ch = t->ch;
    s_w_last_check = now_ms;
    s_w_next = now_ms + WATCH_MS;
}

static void watch_stop(void) { s_w_on = false; s_w_alert = false; }

/* Latest sighting of the target in the live tables */
static bool watch_lookup(const rf_state_t *rf, uint32_t *last, int8_t *rssi, uint8_t *ch)
{
    if (!rf) return false;
    if (s_w_t.is_ap) {
        for (int i = 0; i < RF_MAX_APS; i++)
            if (rf->aps[i].last_ms && !memcmp(rf->aps[i].bssid, s_w_t.mac, 6)) {
                *last = (uint32_t)rf->aps[i].last_ms; *rssi = rf->aps[i].rssi; *ch = rf->aps[i].channel; return true;
            }
        /* a Wi-Fi camera sign lives in the Bluetooth table */
    }
    for (int i = 0; i < RF_MAX_BLE; i++)
        if (rf->ble[i].last_ms && !memcmp(rf->ble[i].mac, s_w_t.mac, 6)) {
            *last = (uint32_t)rf->ble[i].last_ms; *rssi = rf->ble[i].rssi; *ch = 0; return true;
        }
    return false;
}

static void show_toast(const char *msg, uint32_t now_ms);
static void ss_wake_for_alert(void);

/* Once per frame: run a check when one is due */
static void watch_tick(const rf_state_t *rf, uint32_t now_ms)
{
    if (!s_w_on || s_w_paused || (int32_t)(now_ms - s_w_next) < 0) return;
    uint32_t last = 0; int8_t rssi = -127; uint8_t ch = 0;
    bool found = watch_lookup(rf, &last, &rssi, &ch);
    bool seen = found && (int32_t)(last - s_w_last_check) > 0;
    s_w_checks++;
    if (seen) {
        s_w_miss = 0;
        s_w_alert = false;
        s_w_rssi = rssi;
        s_w_seen = last;
        if (s_w_t.is_ap && ch) {
            if (s_w_ch && ch != s_w_ch) s_w_chg++;
            s_w_ch = ch;
        }
    } else if (++s_w_miss >= WATCH_MISSES && !s_w_alert) {
        s_w_alert = true;
        ss_wake_for_alert();
        show_toast("WATCH: TARGET MISSING", now_ms);
    }
    s_w_last_check = now_ms;
    s_w_next = now_ms + WATCH_MS;
}

static const char *auth_name(uint8_t m)
{
    switch (m) {
    case 0:  return "OPEN";      case 1:  return "WEP";
    case 2:  return "WPA";       case 3:  return "WPA2";
    case 4:  return "WPA/WPA2";  case 5:  return "WPA2-ENT";
    case 6:  return "WPA3";      case 7:  return "WPA2/WPA3";
    case 8:  return "WAPI";      case 9:  return "OWE";
    case 10: return "WPA3-192";  case 13: return "DPP";
    case 14: return "WPA3-ENT";  case 15: return "WPA2/3-ENT";
    case 16: return "WPA-ENT";   default: return "UNKNOWN";
    }
}

static uint16_t grade_col(char g)
{
    switch (g) {
    case 'A': return OB_EMERALD;
    case 'B': return OB_CYAN;
    case 'C': return OB_GOLD;
    case 'D': return OB_AMBER;
    default:  return OB_CRIMSON;
    }
}

/* Two action buttons in a row (Signal Finder, Watch, Home Guard) */
#define BTN_Y 204
#define BTN_H 26
static void draw_btn(int x, int w, const char *txt, uint16_t col, bool lit)
{
    if (lit) gfx_fill_round_rect_aa(x, BTN_Y, w, BTN_H, 8, col, 255);
    else gfx_fill_round_rect_aa(x, BTN_Y, w, BTN_H, 8, OB_SURF2, 255);
    gfx_round_rect_aa(x, BTN_Y, w, BTN_H, 8, col);
    gfx_rtext_center(x + w / 2, BTN_Y + 6, txt, lit ? OB_BG : col, RFONT_SM);
}

static bool finder_can_home(void)
{
    return s_find_t.is_ap && strcmp(s_find_t.label, "<hidden>") != 0 && strcmp(s_find_t.label, "TARGET") != 0;
}

static void draw_signal_finder(const rf_state_t *rf, const lora_state_t *lr, uint32_t now_ms)
{
    uint16_t acc = (s_pil == PIL_RED) ? OB_CRIMSON : OB_CYAN;
    draw_top_bar(rf, lr, "SIGNAL FINDER", true, acc);

    /* target */
    draw_cyber_box(8, 32, SCREEN_W - 16, 44, OB_SURF2, acc, acc, 6);
    char fitted[64], l2[64];
    fit_text(fitted, sizeof(fitted), s_find_t.label, SCREEN_W - 90, RFONT_MD);
    gfx_rtext(18, 37, fitted, OB_TEXT, RFONT_MD);
    const uint8_t *m = s_find_t.mac;
    const char *mk = s_find_t.is_ap ? oui_maker_radio(m) : oui_maker(m);
    snprintf(l2, sizeof(l2), "%02X:%02X:%02X:%02X:%02X:%02X%s%s", m[0], m[1], m[2], m[3], m[4], m[5],
             mk ? "  //  " : "", mk ? mk : "");
    fit_text(fitted, sizeof(fitted), l2, SCREEN_W - 40, RFONT_SM);
    gfx_rtext(18, 57, fitted, OB_MUTED, RFONT_SM);
    char kind[12];
    if (s_find_t.is_ap && s_find_t.ch) snprintf(kind, sizeof(kind), "CH %u", (unsigned)s_find_t.ch);
    else snprintf(kind, sizeof(kind), "%s", s_find_t.is_ap ? "WI-FI" : "BLE");
    gfx_rtext_right(SCREEN_W - 18, 38, kind, acc, RFONT_SM);

    /* gauge */
    bool live = rf && rf->focus_on && rf->focus_hits > 0 && now_ms - (uint32_t)rf->focus_ms < 6000;
    int cur = s_fh_n ? s_fh[s_fh_n - 1] : -127;
    const char *hint = "SEARCHING...";
    uint16_t hc = OB_MUTED;
    if (live) {
        int now_avg = find_avg(s_fh_n - 3, 3), before = find_avg(s_fh_n - 6, 3);
        if (cur >= -45)                         { hint = "RIGHT HERE";     hc = OB_EMERALD; }
        else if (s_fh_n >= 6 && now_avg - before >= 3)  { hint = "GETTING WARMER"; hc = OB_GOLD; }
        else if (s_fh_n >= 6 && before - now_avg >= 3)  { hint = "GETTING COLDER"; hc = OB_CYAN; }
        else                                    { hint = "HOLD STEADY";    hc = OB_TEXT; }
    } else if (s_fh_n) {
        hint = "SIGNAL LOST";
        hc = OB_AMBER;
    }
    char big[16];
    if (s_fh_n) snprintf(big, sizeof(big), "%d dBm", cur); else snprintf(big, sizeof(big), "-- dBm");
    gfx_rtext_center(SCREEN_W / 2, 84, big, live ? OB_TEXT : OB_MUTED, RFONT_LG);
    int pct = s_fh_n ? (cur + 100) * 100 / 65 : 0;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int gx = 20, gw = SCREEN_W - 40, gy = 110;
    gfx_fill_round_rect_aa(gx, gy, gw, 16, 8, OB_SURF2, 255);
    gfx_round_rect_aa(gx, gy, gw, 16, 8, OB_BDR);
    uint16_t gc = gfx_lerp_col(OB_CYAN, OB_EMERALD, (uint8_t)(pct * 255 / 100));
    if (pct > 0) gfx_fill_round_rect_aa(gx + 2, gy + 2, 12 + (gw - 16) * pct / 100, 12, 6, gc, 255);
    gfx_rtext_center(SCREEN_W / 2, 131, hint, hc, RFONT_MD);

    /* trace of recent readings, with the best so far */
    draw_cyber_box(8, 152, SCREEN_W - 16, 48, OB_SURF, OB_BDR, acc, 8);
    char best[40];
    if (s_fbest > -127) snprintf(best, sizeof(best), "BEST %d dBm  //  %d READINGS", (int)s_fbest, (int)(rf ? rf->focus_hits : 0));
    else snprintf(best, sizeof(best), "WAITING FOR THE FIRST READING");
    gfx_rtext(18, 156, best, OB_MUTED, RFONT_SM);
    int ty0 = 170, th = 26;
    #define FY(v) (ty0 + th - ((((v) + 100) < 0 ? 0 : (((v) + 100) > 65 ? 65 : ((v) + 100))) * th) / 65)
    if (s_fbest > -127) for (int x = 18; x < SCREEN_W - 18; x += 6) gfx_hline(x, FY(s_fbest), 3, OB_GOLD);
    for (int i = 1; i < s_fh_n; i++) {
        int x0 = 18 + ((i - 1) * (SCREEN_W - 36)) / (FIND_HIST - 1);
        int x1 = 18 + (i * (SCREEN_W - 36)) / (FIND_HIST - 1);
        gfx_thick_line(x0, FY(s_fh[i - 1]), x1, FY(s_fh[i]), acc);
    }
    #undef FY

    /* actions: watch it, or make its network home */
    int bw = (SCREEN_W - 24) / 2;
    bool w = watching(s_find_t.mac);
    draw_btn(8, bw, w ? "WATCHING  //  STOP" : "WATCH", OB_GOLD, w);
    bool home = rf && s_find_t.is_ap && rf->home_ssid[0] && !strcmp(rf->home_ssid, s_find_t.label);
    if (finder_can_home()) draw_btn(16 + bw, bw, home ? "THIS IS HOME" : "SET HOME", OB_EMERALD, home);
}

/* ---- HOME GUARD: your own Wi-Fi, and what changed about it ---- */
#define HG_ROW_Y0 92
#define HG_ROW_H  44
static void draw_home_guard(const rf_state_t *rf, const lora_state_t *lr, uint32_t now_ms)
{
    draw_top_bar(rf, lr, "HOME GUARD", true, OB_CYAN);
    rows_reset(HG_ROW_Y0, HG_ROW_H);
    bool home = rf && rf->home_ssid[0];
    int nw = home ? rf->hg_count : 0;
    uint16_t col = !home ? OB_GOLD : nw ? OB_CRIMSON : OB_EMERALD;
    draw_cyber_box(8, 31, SCREEN_W - 16, 54, OB_SURF2, col, col, 8);
    if (!home) {
        gfx_rtext(18, 36, "NO HOME NETWORK YET", OB_GOLD, RFONT_MD);
        gfx_rtext(18, 60, "SAVE YOURS TO GET WARNED WHEN IT CHANGES", OB_MUTED, RFONT_SM);
        draw_cyber_box(8, 92, SCREEN_W - 16, 140, OB_SURF, OB_BDR, OB_CYAN, 10);
        gfx_rtext(20, 102, "1. OPEN WI-FI RECON OR SECURITY CHECK", OB_TEXT, RFONT_SM);
        gfx_rtext(20, 122, "2. TAP YOUR NETWORK", OB_TEXT, RFONT_SM);
        gfx_rtext(20, 142, "3. TAP SET HOME", OB_TEXT, RFONT_SM);
        gfx_rtext(20, 170, "WARNS ABOUT: AN UNKNOWN RADIO USING YOUR", OB_MUTED, RFONT_SM);
        gfx_rtext(20, 186, "NAME, WEAKER SECURITY, OR WPS SWITCHED ON.", OB_MUTED, RFONT_SM);
        gfx_rtext(20, 206, "MESH AND DUAL-BAND RADIOS ARE ADDED TOO.", OB_MUTED, RFONT_SM);
        return;
    }
    char nm[40], l2[64];
    fit_text(nm, sizeof(nm), rf->home_ssid, SCREEN_W - 120, RFONT_MD);
    gfx_rtext(18, 36, nm, OB_TEXT, RFONT_MD);
    if (nw) snprintf(l2, sizeof(l2), "%u RADIOS  //  %lu CHECKS  //  %d WARNING%s", (unsigned)rf->home_radios,
                     (unsigned long)rf->home_checks, nw, nw == 1 ? "" : "S");
    else snprintf(l2, sizeof(l2), "%u RADIOS  //  %lu CHECKS  //  ALL CLEAR", (unsigned)rf->home_radios,
                  (unsigned long)rf->home_checks);
    gfx_rtext(18, 60, l2, nw ? OB_RED_GLOW : OB_EMERALD, RFONT_SM);
    gfx_fill_round_rect_aa(SCREEN_W - 92, 38, 74, 22, 7, OB_SURF, 255);
    gfx_round_rect_aa(SCREEN_W - 92, 38, 74, 22, 7, OB_MUTED);
    gfx_rtext_center(SCREEN_W - 55, 42, "FORGET", OB_MUTED, RFONT_SM);

    if (!nw) {
        draw_cyber_box(8, 92, SCREEN_W - 16, 140, OB_SURF, OB_BDR, OB_EMERALD, 10);
        gfx_rtext_center(SCREEN_W / 2, 122, "YOUR NETWORK LOOKS AS SAVED", OB_EMERALD, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 152, "CHECKED AFTER EVERY WI-FI SURVEY", OB_MUTED, RFONT_SM);
        gfx_rtext_center(SCREEN_W / 2, 170, "A CHANGE MUST SHOW UP TWICE IN A ROW", OB_MUTED, RFONT_SM);
        return;
    }
    for (int i = 0; i < nw && i < 3; i++) {
        const rf_hg_warn_t *w = &rf->hg[i];
        int y = HG_ROW_Y0 + i * HG_ROW_H;
        draw_cyber_box(8, y, SCREEN_W - 16, HG_ROW_H - 4, OB_SURF, OB_BDR_DIM, OB_CRIMSON, 6);
        ob_fill(8, y + 4, 3, HG_ROW_H - 12, OB_CRIMSON);
        char t[64], d[80], fitted[80];
        if (w->kind == HG_STRANGER) snprintf(t, sizeof(t), "UNKNOWN RADIO USES YOUR NAME");
        else if (w->kind == HG_WEAKER) snprintf(t, sizeof(t), "WEAKER: %s -> %s", auth_name(w->was_auth), auth_name(w->auth));
        else snprintf(t, sizeof(t), "WPS SWITCHED ON");
        fit_text(fitted, sizeof(fitted), t, SCREEN_W - 110, RFONT_SM);
        gfx_rtext(18, y + 4, fitted, OB_RED_GLOW, RFONT_SM);
        const char *mk = (w->bssid[0] & 0x02) ? NULL : oui_maker_radio(w->bssid);   /* made-up address: no maker */
        char age[8];
        fmt_age(age, sizeof(age), (now_ms - (uint32_t)w->ms) / 1000);
        snprintf(d, sizeof(d), "%02X:%02X:%02X:%02X%s%s  //  CH%u  //  %ddBm  //  %s", w->bssid[2], w->bssid[3],
                 w->bssid[4], w->bssid[5], mk ? " " : "", mk ? mk : "", (unsigned)w->channel, (int)w->rssi, age);
        fit_text(fitted, sizeof(fitted), d, SCREEN_W - 110, RFONT_SM);
        gfx_rtext(18, y + 21, fitted, OB_MUTED, RFONT_SM);
        gfx_fill_round_rect_aa(SCREEN_W - 84, y + 9, 66, 22, 7, OB_GOLD, 255);
        gfx_rtext_center(SCREEN_W - 51, y + 13, "TRUST", OB_BG, RFONT_SM);
        rows_add(w->bssid, true, w->channel, rf->home_ssid);
    }
}

/* ---- WATCH MODE ---- */
static void draw_watch(const rf_state_t *rf, const lora_state_t *lr, uint32_t now_ms)
{
    draw_top_bar(rf, lr, "WATCH MODE", true, OB_CYAN);
    if (!s_w_on) {
        draw_cyber_box(8, 31, SCREEN_W - 16, 201, OB_SURF, OB_BDR, OB_GOLD, 10);
        gfx_rtext_center(SCREEN_W / 2, 52, "NOTHING WATCHED YET", OB_GOLD, RFONT_MD);
        gfx_rtext(20, 86, "1. OPEN SURVEILLANCE, WI-FI RECON OR", OB_TEXT, RFONT_SM);
        gfx_rtext(20, 102, "   SECURITY CHECK AND TAP A DEVICE", OB_TEXT, RFONT_SM);
        gfx_rtext(20, 122, "2. TAP WATCH ON THE SIGNAL FINDER", OB_TEXT, RFONT_SM);
        gfx_rtext(20, 154, "IT IS CHECKED EVERY 30 S. AFTER 3 MISSES", OB_MUTED, RFONT_SM);
        gfx_rtext(20, 170, "IN A ROW IT RAISES AN ALERT.", OB_MUTED, RFONT_SM);
        gfx_rtext(20, 194, "PHONES ROTATE BLUETOOTH ADDRESSES, SO", OB_MUTED, RFONT_SM);
        gfx_rtext(20, 210, "THEY MAY DROP OUT ON THEIR OWN.", OB_MUTED, RFONT_SM);
        return;
    }
    /* target */
    draw_cyber_box(8, 31, SCREEN_W - 16, 44, OB_SURF2, OB_CYAN, OB_CYAN, 6);
    char fitted[64], l2[64];
    fit_text(fitted, sizeof(fitted), s_w_t.label, SCREEN_W - 90, RFONT_MD);
    gfx_rtext(18, 35, fitted, OB_TEXT, RFONT_MD);
    const uint8_t *m = s_w_t.mac;
    const char *mk = s_w_t.is_ap ? oui_maker_radio(m) : oui_maker(m);
    snprintf(l2, sizeof(l2), "%02X:%02X:%02X:%02X:%02X:%02X%s%s", m[0], m[1], m[2], m[3], m[4], m[5], mk ? "  //  " : "", mk ? mk : "");
    fit_text(fitted, sizeof(fitted), l2, SCREEN_W - 40, RFONT_SM);
    gfx_rtext(18, 55, fitted, OB_MUTED, RFONT_SM);
    gfx_rtext_right(SCREEN_W - 18, 36, s_w_t.is_ap ? "WI-FI" : "BLE", OB_CYAN, RFONT_SM);

    /* status */
    const char *st; uint16_t sc;
    char sbuf[32];
    if (s_w_paused) { st = "PAUSED"; sc = OB_MUTED; }
    else if (s_w_alert) { st = "!! MISSING !!"; sc = OB_CRIMSON; }
    else if (s_w_miss) { snprintf(sbuf, sizeof(sbuf), "MISSED %lu OF %d", (unsigned long)s_w_miss, WATCH_MISSES); st = sbuf; sc = OB_GOLD; }
    else if (!s_w_checks) { st = "FIRST CHECK SOON"; sc = OB_MUTED; }
    else { st = "IN RANGE"; sc = OB_EMERALD; }
    draw_cyber_box(8, 80, SCREEN_W - 16, 40, OB_SURF, sc, sc, 8);
    gfx_rtext_center(SCREEN_W / 2, 88, st, sc, RFONT_LG);

    /* stats */
    char v[6][16];
    const char *lab[6] = { "LAST SIGNAL", "LAST SEEN", "NEXT CHECK", "CHECKS", "MISSES", s_w_t.is_ap ? "CH CHANGES" : "INTERVAL" };
    if (s_w_rssi > -127) snprintf(v[0], 16, "%d dBm", (int)s_w_rssi); else snprintf(v[0], 16, "--");
    if (s_w_seen) { char a[8]; fmt_age(a, sizeof(a), (now_ms - s_w_seen) / 1000); snprintf(v[1], 16, "%s AGO", a); }
    else snprintf(v[1], 16, "NOT YET");
    if (s_w_paused) snprintf(v[2], 16, "--");
    else { int32_t left = (int32_t)(s_w_next - now_ms); snprintf(v[2], 16, "%lds", (long)(left > 0 ? (left + 999) / 1000 : 0)); }
    snprintf(v[3], 16, "%lu", (unsigned long)s_w_checks);
    snprintf(v[4], 16, "%lu IN A ROW", (unsigned long)s_w_miss);
    if (s_w_t.is_ap) snprintf(v[5], 16, "%lu", (unsigned long)s_w_chg); else snprintf(v[5], 16, "30 s");
    int cw = (SCREEN_W - 28) / 3;
    for (int i = 0; i < 6; i++) {
        int x = 8 + (i % 3) * (cw + 6), y = 126 + (i / 3) * 38;
        draw_cyber_box(x, y, cw, 34, OB_INSET, OB_BDR_DIM, OB_CYAN, 5);
        gfx_rtext_center(x + cw / 2, y + 3, v[i], i == 4 && s_w_miss ? OB_GOLD : OB_TEXT, RFONT_SM);
        gfx_rtext_center(x + cw / 2, y + 18, lab[i], OB_MUTED, RFONT_SM);
    }
    int bw = (SCREEN_W - 24) / 2;
    draw_btn(8, bw, s_w_paused ? "RESUME" : "PAUSE", OB_GOLD, false);
    draw_btn(16 + bw, bw, "STOP WATCHING", OB_CRIMSON, false);
}

/* ---- ZIGBEE SCAN: 802.15.4 energy and the networks heard (C5 boards) ---- */
static void draw_mesh_scan(const rf_state_t *rf, const lora_state_t *lr, uint32_t now_ms)
{
    draw_top_bar(rf, lr, "ZIGBEE SCAN", true, OB_CYAN);
    draw_cyber_box(8, 31, SCREEN_W - 16, 66, OB_SURF, OB_BDR, OB_CYAN, 8);
    gfx_rtext(18, 35, "802.15.4 ENERGY  //  CH 11-26", OB_CYAN, RFONT_SM);
    int bw = (SCREEN_W - 40) / RF_ED_CHANNELS;
    int quiet = 0, qdb = 0;
    for (int i = 0; i < RF_ED_CHANNELS; i++) {
        int dbm = rf ? rf->ed_dbm[i] : -100;
        int lvl = (dbm + 100) * 100 / 60;
        if (lvl < 4) lvl = 4;
        if (lvl > 100) lvl = 100;
        int bh = lvl * 26 / 100;
        bool lis = rf && rf->mesh_listen_ch == 11 + i;
        uint16_t c = lvl > 66 ? OB_CRIMSON : lvl > 36 ? OB_GOLD : OB_CYAN;
        ob_fill(20 + i * bw, 80 - bh, bw - 3, bh, c);
        if (lis) gfx_hline(20 + i * bw, 82, bw - 3, OB_TEXT);
        if (i == 0 || dbm < qdb) { qdb = dbm; quiet = 11 + i; }
        if ((i & 3) == 0) { char cl[4]; snprintf(cl, sizeof(cl), "%d", 11 + i); gfx_rtext(20 + i * bw, 84, cl, OB_MUTED, RFONT_SM); }
    }
    char q[24];
    snprintf(q, sizeof(q), "QUIETEST CH %d", quiet);
    gfx_rtext_right(SCREEN_W - 18, 35, q, OB_EMERALD, RFONT_SM);

    if (!rf || !rf->mesh_capable) {
        draw_cyber_box(8, 104, SCREEN_W - 16, 128, OB_SURF, OB_BDR, OB_GOLD, 10);
        gfx_rtext_center(SCREEN_W / 2, 140, "NEEDS A C5 BOARD", OB_GOLD, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 168, "THE 802.15.4 RADIO IS ON T-DONGLE-C5 AND NM-CYD-C5", OB_MUTED, RFONT_SM);
        return;
    }
    int n = rf->mesh_count;
    const int vis = 4;
    int off = clamp_scroll(n, vis);
    for (int r = 0; r < vis && off + r < n; r++) {
        const rf_mesh_t *m = &rf->meshes[off + r];
        int y = 104 + r * 32;
        uint16_t c = m->thread ? OB_VIOLET : OB_GOLD;
        draw_cyber_box(8, y, SCREEN_W - 20, 29, OB_SURF, OB_BDR_DIM, c, 5);
        ob_fill(8, y + 4, 3, 21, c);
        gfx_fill_round_rect_aa(16, y + 5, 60, 19, 6, c, 255);
        gfx_rtext_center(46, y + 8, m->thread ? "THREAD" : "ZIGBEE", OB_BG, RFONT_SM);
        char l[72], age[8];
        fmt_age(age, sizeof(age), (now_ms - (uint32_t)m->last_ms) / 1000);
        snprintf(l, sizeof(l), "PAN %04X  CH%u  %ddBm  %u DEV  %s", (unsigned)m->pan,
                 (unsigned)m->channel, (int)m->rssi, (unsigned)m->devices, age);
        char fitted[72];
        fit_text(fitted, sizeof(fitted), l, SCREEN_W - 100, RFONT_SM);
        gfx_rtext(84, y + 8, fitted, OB_TEXT, RFONT_SM);
    }
    draw_scrollbar(SCREEN_W - 8, 104, 126, n, vis, off, OB_CYAN);
    if (n == 0) {
        char l[48];
        snprintf(l, sizeof(l), "LISTENING ON CH %u...", (unsigned)(rf->mesh_listen_ch ? rf->mesh_listen_ch : 11));
        draw_cyber_box(8, 104, SCREEN_W - 16, 128, OB_SURF, OB_BDR, OB_CYAN, 10);
        gfx_rtext_center(SCREEN_W / 2, 134, l, OB_CYAN, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 164, "A FULL ROUND OF 16 CHANNELS TAKES 16 S", OB_MUTED, RFONT_SM);
        gfx_rtext_center(SCREEN_W / 2, 182, "IT NEVER JOINS OR DECRYPTS A NETWORK", OB_MUTED, RFONT_SM);
    }
}

/* ---- SECURITY CHECK: every network graded A..F, weakest first ---- */
static int graded_aps(const rf_state_t *rf, int idx[RF_MAX_APS], char g[RF_MAX_APS])
{
    int n = 0;
    if (!rf) return 0;
    for (int i = 0; i < RF_MAX_APS; i++) {
        if (rf->aps[i].last_ms == 0) continue;
        g[i] = rd_grade(rf->aps[i].auth_mode, rf->aps[i].wps, NULL);
        int j = n++;
        while (j > 0 && (g[idx[j - 1]] < g[i] || (g[idx[j - 1]] == g[i] && rf->aps[idx[j - 1]].rssi < rf->aps[i].rssi))) {
            idx[j] = idx[j - 1]; j--;
        }
        idx[j] = i;
    }
    return n;
}

static void draw_security(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SECURITY CHECK", true, OB_CRIMSON);
    int idx[RF_MAX_APS];
    char g[RF_MAX_APS];
    int n = graded_aps(rf, idx, g);
    int cnt[5] = { 0 };                 /* A B C D F */
    for (int i = 0; i < n; i++) { char c = g[idx[i]]; cnt[c == 'F' ? 4 : c - 'A' < 4 ? c - 'A' : 4]++; }
    draw_cyber_box(8, 31, SCREEN_W - 16, 24, OB_SURF2, OB_CRIMSON, OB_CRIMSON, 6);
    static const char L[5] = { 'A', 'B', 'C', 'D', 'F' };
    int sx = (SCREEN_W - 32) / 5;
    for (int i = 0; i < 5; i++) {
        char b[12];
        snprintf(b, sizeof(b), "%c  %d", L[i], cnt[i]);
        gfx_rtext_center(16 + sx * i + sx / 2, 36, b, grade_col(L[i]), RFONT_SM);
    }
    const int vis = 4;
    int off = clamp_scroll(n, vis);
    rows_reset(60, 43);
    for (int r = 0; r < vis && off + r < n; r++) {
        const rf_ap_t *a = &rf->aps[idx[off + r]];
        char gr = g[idx[off + r]];
        const char *why;
        rd_grade(a->auth_mode, a->wps, &why);
        if (a->flag_twin) why = "Seen open and locked";
        uint16_t gc = grade_col(gr);
        int y = 60 + r * 43;
        draw_cyber_box(8, y, SCREEN_W - 20, 39, OB_SURF, r == 0 ? OB_MUTED : OB_BDR_DIM, gc, 5);
        gfx_fill_round_rect_aa(14, y + 5, 30, 29, 7, gc, 255);
        char gs[2] = { gr, 0 };
        gfx_rtext_center(29, y + 9, gs, OB_BG, RFONT_MD);
        char ss[40], w2[64], up[40];
        fit_text(ss, sizeof(ss), a->ssid[0] ? a->ssid : "<hidden>", SCREEN_W - 150, RFONT_MD);
        gfx_rtext(52, y + 3, ss, a->ssid[0] ? OB_TEXT : OB_MUTED, RFONT_MD);
        snprintf(up, sizeof(up), "%s", why);
        for (char *c = up; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
        snprintf(w2, sizeof(w2), "%s", up);
        char fitted[64];
        fit_text(fitted, sizeof(fitted), w2, SCREEN_W - 150, RFONT_SM);
        gfx_rtext(52, y + 21, fitted, a->flag_twin ? OB_CRIMSON : gc, RFONT_SM);
        char rt[24];
        snprintf(rt, sizeof(rt), "CH%u  %d", (unsigned)a->channel, (int)a->rssi);
        gfx_rtext_right(SCREEN_W - 18, y + 5, rt, OB_MUTED, RFONT_SM);
        gfx_rtext_right(SCREEN_W - 18, y + 21, auth_name(a->auth_mode), OB_MUTED, RFONT_SM);
        rows_add(a->bssid, true, a->channel, a->ssid[0] ? a->ssid : "<hidden>");
    }
    draw_scrollbar(SCREEN_W - 8, 60, 172, n, vis, off, OB_CRIMSON);
    if (n == 0) gfx_rtext_center(SCREEN_W / 2, 130, "SWEEPING WI-FI CHANNELS...", OB_CRIMSON, RFONT_MD);
}

static void draw_probe_osint(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "PROBE OSINT", true, OB_CRIMSON);
    int n = rf ? rf->probe_count : 0;
    const int vis = 5;
    int off = clamp_scroll(n, vis);
    for (int r = 0; r < vis && off + r < n; r++) {
        /* newest probe last in the table: show newest first */
        const rf_probe_t *pr = &rf->probes[n - 1 - (off + r)];
        int y = 34 + r * 41;
        draw_cyber_box(8, y, SCREEN_W - 20, 37, OB_SURF, OB_BDR_DIM, OB_CRIMSON, 5);
        ob_fill(8, y + 4, 3, 29, OB_CRIMSON);
        char ss[40];
        fit_text(ss, sizeof(ss), pr->ssid, SCREEN_W - 40, RFONT_MD);
        gfx_rtext(18, y + 4, ss, OB_TEXT, RFONT_MD);
        char mb[40];
        snprintf(mb, sizeof(mb), "SRC %02X:%02X:%02X // %d dBm",
                 pr->src_mac[3], pr->src_mac[4], pr->src_mac[5], (int)pr->rssi);
        gfx_rtext(18, y + 21, mb, OB_AMBER, RFONT_SM);
    }
    draw_scrollbar(SCREEN_W - 8, 34, 200, n, vis, off, OB_CRIMSON);
    if (n == 0) {
        draw_cyber_box(16, 94, SCREEN_W - 32, 74, OB_SURF, OB_BDR, OB_CRIMSON, 10);
        gfx_rtext_center(SCREEN_W / 2, 112, "SNIFFING PROBE REQUESTS...", OB_CRIMSON, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 136, "CAPTURING SAVED CLIENT SSIDS", OB_MUTED, RFONT_SM);
    }
}

static void draw_lab_beacon(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "LAB BEACON", true, OB_CRIMSON);
    bool on = rf && rf->beacon_lab_active;
    bool ap = rf && rf->ap_running;
    uint16_t col = on ? OB_CRIMSON : OB_GOLD;
    draw_cyber_box(14, 42, SCREEN_W - 28, 128, OB_SURF, col, col, 12);
    gfx_rtext_center(SCREEN_W / 2, 58, "AUTHORIZED IDS TEST LAB", OB_TEXT, RFONT_MD);
    gfx_rtext_center(SCREEN_W / 2, 84, "BROADCASTS BENIGN OBSIDIA-LAB BEACONS", OB_MUTED, RFONT_SM);
    gfx_rtext_center(SCREEN_W / 2, 102, "TO VERIFY BLUE TEAM ALERT PIPELINES", OB_MUTED, RFONT_SM);
    char tx[44];
    if (on && ap) snprintf(tx, sizeof(tx), "PAUSED: STOP WEB AP TO TRANSMIT");
    else snprintf(tx, sizeof(tx), "STATE: %s  //  TX: %lu", on ? "ACTIVE" : "OFF", (unsigned long)(rf ? rf->beacon_lab_tx : 0));
    gfx_rtext_center(SCREEN_W / 2, 130, tx, (on && ap) ? OB_AMBER : col, RFONT_MD);

    ob_fill(36, 184, SCREEN_W - 72, 34, on ? OB_CRIMSON : OB_GOLD);
    gfx_rtext_center(SCREEN_W / 2, 193, on ? "STOP LAB BEACON" : "ARM LAB BEACON", OB_BG, RFONT_MD);
}

static void draw_dj_trackid(const rf_state_t *rf, const freq_state_t *fq, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "TRACK ID // LOG", true, OB_VIOLET);

    draw_cyber_box(8, 32, SCREEN_W - 16, 46, OB_SURF2, OB_VIOLET, OB_GOLD, 8);
    char top[48];
    snprintf(top, sizeof(top), "%u.%u BPM // %s %s // %s",
             fq ? fq->bpm_x10 / 10 : 0, fq ? fq->bpm_x10 % 10 : 0,
             fq ? freq_camelot_code(fq->camelot_idx) : "--",
             fq ? freq_key_name(fq->camelot_idx) : "",
             (fq && fq->mic_active) ? "MIC LIVE" : "TAP");
    gfx_rtext(16, 38, top, OB_GOLD, RFONT_MD);
    gfx_rtext(16, 58, (fq && fq->last_id_status[0]) ? fq->last_id_status : "READY // TAP TO CLIP", OB_TEXT, RFONT_SM);

    int y = 84;
    int cnt = fq ? fq->tag_count : 0;
    int shown = 0;
    for (int i = cnt - 1; i >= 0 && shown < 3; i--, shown++) {
        const trackid_tag_t *t = &fq->tags[i];
        draw_cyber_box(8, y, SCREEN_W - 16, 32, OB_SURF, OB_BDR_DIM, OB_VIOLET, 5);
        gfx_rtext(16, y + 4, t->label[0] ? t->label : "TRACK CLIP", OB_TEXT, RFONT_SM);
        char meta[40];
        snprintf(meta, sizeof(meta), "%u.%u BPM // %s %s",
                 t->bpm_x10 / 10, t->bpm_x10 % 10,
                 freq_camelot_code(t->camelot_idx), freq_key_name(t->camelot_idx));
        gfx_rtext(16, y + 17, meta, OB_MUTED, RFONT_SM);
        char ts[16];
        snprintf(ts, sizeof(ts), "%02lu:%02lu", (unsigned long)(t->ts_sec / 60), (unsigned long)(t->ts_sec % 60));
        gfx_rtext_right(SCREEN_W - 16, y + 10, ts, OB_GOLD, RFONT_SM);
        y += 35;
    }
    if (shown == 0) {
        draw_cyber_box(12, 92, SCREEN_W - 24, 84, OB_SURF, OB_BDR, OB_VIOLET, 8);
        gfx_rtext_center(SCREEN_W / 2, 110, "NO TRACKS LOGGED YET", OB_VIOLET, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 134, "SAVES 4s .WAV + YOUTUBE CHAPTERS", OB_MUTED, RFONT_SM);
        gfx_rtext_center(SCREEN_W / 2, 152, "TO /sdcard/OBSIDIA/clips/", OB_GOLD, RFONT_SM);
    }

    ob_fill(14, SCREEN_H - 38, SCREEN_W - 28, 30, OB_VIOLET);
    ob_rect(12, SCREEN_H - 40, SCREEN_W - 24, 34, OB_CRIMSON);
    gfx_rtext_center(SCREEN_W / 2, SCREEN_H - 30, "1-TAP TRACK ID + WAV CLIP", OB_BG, RFONT_MD);
}

static void draw_dj_deck(const rf_state_t *rf, const freq_state_t *fq, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "BPM // PITCH", true, OB_VIOLET);
    bool hit = fq && fq->beat_hit;

    draw_cyber_box(8, 34, 148, 114, OB_SURF, hit ? OB_GOLD : OB_BDR, hit ? OB_GOLD : OB_CRIMSON, 10);
    gfx_rtext(18, 42, "LIVE BPM", OB_MUTED, RFONT_SM);
    char bstr[16];
    if (fq && fq->bpm_x10 >= 200) snprintf(bstr, sizeof(bstr), "%u.%u", fq->bpm_x10 / 10, fq->bpm_x10 % 10);
    else snprintf(bstr, sizeof(bstr), "--.-");
    gfx_rtext(18, 62, bstr, hit ? OB_GOLD : OB_TEXT, RFONT_LG);
    ob_fill(16, 114, 62, 24, OB_VIOLET);
    gfx_rtext_center(47, 120, "TAP", OB_BG, RFONT_SM);
    draw_cyber_box(84, 114, 64, 24, OB_INSET, OB_GOLD, OB_GOLD, 4);
    gfx_rtext_center(116, 120, "1/2|2x", OB_GOLD, RFONT_SM);

    draw_cyber_box(164, 34, 148, 114, OB_SURF, OB_VIOLET, OB_VIOLET, 10);
    gfx_rtext(174, 42, "CDJ PITCH CALC", OB_MUTED, RFONT_SM);
    int p100 = fq ? fq->pitch_pct_x100 : 0;
    char pstr[20];
    snprintf(pstr, sizeof(pstr), "%+d.%02d%%", p100 / 100, (p100 < 0 ? -p100 : p100) % 100);
    uint16_t pcol = (p100 == 0) ? OB_EMERALD : (p100 > 600 || p100 < -600) ? OB_CRIMSON : OB_GOLD;
    gfx_rtext(174, 62, pstr, pcol, RFONT_LG);

    char tstr[24];
    snprintf(tstr, sizeof(tstr), "TGT %u.0", fq ? fq->target_bpm_x10 / 10 : 128);
    draw_cyber_box(172, 114, 30, 24, OB_INSET, OB_CRIMSON, OB_CRIMSON, 4);
    gfx_rtext_center(187, 120, "-", OB_TEXT, RFONT_MD);
    gfx_rtext_center(238, 120, tstr, OB_TEXT, RFONT_SM);
    draw_cyber_box(274, 114, 30, 24, OB_INSET, OB_EMERALD, OB_EMERALD, 4);
    gfx_rtext_center(289, 120, "+", OB_TEXT, RFONT_MD);

    draw_cyber_box(8, 156, SCREEN_W - 16, 74, OB_SURF, OB_BDR, OB_VIOLET, 8);
    for (int i = 0; i < 12; i++) {
        int val = fq ? fq->chroma[i] : 0;
        int bh = (val * 50) / 100;
        if (bh < 5) bh = 5;
        int bx = 20 + i * 24;
        uint16_t bc = (i % 3 == 0) ? OB_CRIMSON : (i % 3 == 1) ? OB_VIOLET : OB_GOLD;
        ob_fill(bx, 220 - bh, 16, bh, bc);
        gfx_hline(bx, 220 - bh, 16, OB_TEXT);
    }
}

static void draw_dj_scales(const rf_state_t *rf, const freq_state_t *fq, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "CAMELOT // SCALES", true, OB_VIOLET);

    uint8_t k = fq ? fq->camelot_idx : 7;
    uint8_t m1 = 0, p1 = 0, rel = 0;
    freq_harmonic_neighbors(k, &m1, &p1, &rel);
    uint8_t boost = freq_camelot_boost(k);

    draw_cyber_box(8, 32, SCREEN_W - 16, 56, OB_SURF, OB_VIOLET, OB_GOLD, 8);
    draw_cyber_box(14, 42, 26, 36, OB_INSET, OB_CRIMSON, OB_CRIMSON, 4);
    gfx_rtext_center(27, 52, "<", OB_TEXT, RFONT_MD);
    char kstr[20];
    snprintf(kstr, sizeof(kstr), "%s %s", freq_camelot_code(k), freq_key_name(k));
    gfx_rtext(48, 46, kstr, OB_GOLD, RFONT_LG);
    draw_cyber_box(140, 42, 26, 36, OB_INSET, OB_CRIMSON, OB_CRIMSON, 4);
    gfx_rtext_center(153, 52, ">", OB_TEXT, RFONT_MD);

    char s1[24], s2[24], s3[24];
    snprintf(s1, sizeof(s1), "SMOOTH: %s/%s", freq_camelot_code(m1), freq_camelot_code(p1));
    snprintf(s2, sizeof(s2), "MOOD:   %s", freq_camelot_code(rel));
    snprintf(s3, sizeof(s3), "BOOST:  %s", freq_camelot_code(boost));
    gfx_rtext(176, 37, s1, OB_CYAN, RFONT_SM);
    gfx_rtext(176, 53, s2, OB_VIOLET, RFONT_SM);
    gfx_rtext(176, 69, s3, OB_EMERALD, RFONT_SM);

    char smode[40];
    snprintf(smode, sizeof(smode), "SCALE: %s  (TAP TO CYCLE)",
             fq ? freq_scale_mode_name(fq->scale_mode) : "NAT MINOR");
    draw_cyber_box(8, 94, SCREEN_W - 16, 26, OB_SURF2, OB_GOLD, OB_GOLD, 6);
    gfx_rtext_center(SCREEN_W / 2, 100, smode, OB_GOLD, RFONT_SM);

    draw_cyber_box(8, 126, SCREEN_W - 16, 104, OB_INSET, OB_BDR, OB_VIOLET, 8);
    uint16_t mask = fq ? fq->scale_mask : 0x05ADU;
    uint8_t root = freq_camelot_root(k);
    static const uint8_t WHITE_PC[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const char   *WHITE_NM[7] = { "C","D","E","F","G","A","B" };
    static const int8_t  BLACK_PC[6] = { 1, 3, -1, 6, 8, 10 };

    int kw = 40, kx0 = 20, ky0 = 136, kh = 84;
    for (int i = 0; i < 7; i++) {
        uint8_t pc = WHITE_PC[i];
        bool in_s = (mask & (1U << pc)) != 0;
        bool is_r = (pc == root);
        uint16_t fill = is_r ? OB_GOLD : in_s ? OB_VIOLET : rgb565(28, 22, 32);
        int x = kx0 + i * kw;
        ob_fill(x + 2, ky0, kw - 4, kh, fill);
        ob_rect(x + 2, ky0, kw - 4, kh, is_r ? OB_TEXT : OB_CRIMSON);
        gfx_rtext_center(x + kw / 2, ky0 + kh - 18, WHITE_NM[i], (is_r || in_s) ? OB_BG : OB_MUTED, RFONT_SM);
    }
    for (int i = 0; i < 6; i++) {
        if (BLACK_PC[i] < 0) continue;
        uint8_t pc = (uint8_t)BLACK_PC[i];
        bool in_s = (mask & (1U << pc)) != 0;
        bool is_r = (pc == root);
        uint16_t fill = is_r ? OB_GOLD : in_s ? OB_CRIMSON : OB_BG;
        int x = kx0 + (i + 1) * kw - 12;
        ob_fill(x, ky0, 24, 50, fill);
        ob_rect(x, ky0, 24, 50, is_r ? OB_TEXT : in_s ? OB_RED_GLOW : OB_BDR);
    }
}

static void draw_dj_spectrum(const rf_state_t *rf, const freq_state_t *fq, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SOUNDCHECK RTA", true, OB_VIOLET);
    int db = fq ? (int)fq->spl_db : 60;
    int pk = fq ? (int)fq->peak_db : 60;
    const char *zone = (db >= 102) ? "REDLINE!" : (db >= 94) ? "EARPLUGS" : (db >= 85) ? "CAUTION" : "SAFE";
    uint16_t zcol = (db >= 102) ? OB_CRIMSON : (db >= 94) ? OB_AMBER : (db >= 85) ? OB_GOLD : OB_EMERALD;

    draw_cyber_box(8, 32, SCREEN_W - 16, 36, OB_SURF2, zcol, zcol, 6);
    char sbuf[48];
    snprintf(sbuf, sizeof(sbuf), "SPL %d dB  (PK %d)  //  %s", db, pk, zone);
    gfx_rtext(16, 42, sbuf, zcol, RFONT_MD);

    draw_cyber_box(8, 74, SCREEN_W - 16, 102, OB_SURF, OB_BDR, OB_VIOLET, 8);
    for (int i = 0; i < FREQ_EQ_BINS; i++) {
        int v = fq ? fq->eq[i] : 0;
        int bh = (v * 82) / 100;
        if (bh < 4) bh = 4;
        int bx = 20 + i * 24;
        uint16_t c = (v > 75) ? OB_CRIMSON : (v > 45) ? OB_GOLD : OB_VIOLET;
        ob_fill(bx, 168 - bh, 16, bh, c);
        gfx_hline(bx, 168 - bh, 16, OB_TEXT);
    }

    draw_cyber_box(8, 182, SCREEN_W - 16, 50, OB_SURF2, OB_BDR, OB_GOLD, 6);
    const char *bl[3] = { "LOW", "MID", "HIGH" };
    int bv[3] = { fq ? fq->low_pct : 0, fq ? fq->mid_pct : 0, fq ? fq->high_pct : 0 };
    uint16_t bc[3] = { OB_CRIMSON, OB_GOLD, OB_CYAN };
    for (int i = 0; i < 3; i++) {
        int bx = 18 + i * 98;
        char t[16];
        snprintf(t, sizeof(t), "%s %d%%", bl[i], bv[i]);
        gfx_rtext(bx, 188, t, bc[i], RFONT_SM);
        draw_led_bar(bx, 206, 86, 12, bv[i], bc[i]);
    }
}

static void draw_lora_chat(const rf_state_t *rf, const lora_state_t *lr, uint32_t now_ms)
{
    draw_top_bar(rf, lr, "LORA MESH", true, OB_EMERALD);

    lora_mode_t m = lr ? lr->mode : LORA_MODE_BOTH;
    const char *lbls[4] = { "BOTH", "MESHTASTIC", "MESHCORE", "OFF" };
    uint16_t cols[4] = { OB_EMERALD, OB_CYAN, OB_GOLD, OB_CRIMSON };
    int xs[4] = { 8, 60, 152, 236 };
    int ws[4] = { 48, 88, 80, 40 };
    for (int i = 0; i < 4; i++) {
        bool on = ((int)m == i);
        draw_cyber_box(xs[i], 32, ws[i], 22,
                       on ? gfx_blend(OB_BG, cols[i], 70) : OB_SURF,
                       on ? cols[i] : OB_BDR_DIM, cols[i], on ? 5 : 0);
        gfx_rtext_center(xs[i] + ws[i] / 2, 37, lbls[i], on ? OB_TEXT : OB_MUTED, RFONT_SM);
    }
    /* live RX network dot in BOTH mode */
    if (lr && m == LORA_MODE_BOTH) {
        uint16_t dc = (lr->active_rx_net == LORA_NET_MESHTASTIC) ? OB_CYAN : OB_GOLD;
        ob_fill(SCREEN_W - 12, 39, 6, 8, dc);
    }

    int n = lr ? lr->msg_count : 0;
    const int vis = 4;
    int off = clamp_scroll(n, vis);
    if (lr && n > 0) {
        for (int r = 0; r < vis && off + r < n; r++) {
            const lora_msg_t *msg = &lr->msgs[off + r];
            int y = 58 + r * 37;
            bool is_mt = (msg->net == LORA_NET_MESHTASTIC);
            uint16_t nc = msg->outgoing ? OB_EMERALD : (is_mt ? OB_CYAN : OB_GOLD);
            draw_cyber_box(8, y, SCREEN_W - 20, 34, msg->outgoing ? OB_SURF2 : OB_SURF, OB_BDR_DIM, nc, 4);
            ob_fill(13, y + 4, 22, 13, nc);
            gfx_rtext_center(24, y + 4, msg->outgoing ? "TX" : (is_mt ? "MT" : "MC"), OB_BG, RFONT_SM);
            char who[24];
            fit_text(who, sizeof(who), msg->sender, 150, RFONT_SM);
            gfx_rtext(41, y + 3, who, OB_TEXT, RFONT_SM);
            char meta[32], age[8];
            fmt_age(age, sizeof(age), msg->age_sec);
            if (msg->outgoing) snprintf(meta, sizeof(meta), "%s", age);
            else snprintf(meta, sizeof(meta), "%ddBm %+ddB %uh %s", (int)msg->rssi, (int)msg->snr, (unsigned)msg->hops, age);
            gfx_rtext_right(SCREEN_W - 18, y + 3, meta, nc, RFONT_SM);
            char tb[LORA_MAX_TEXT];
            fit_text(tb, sizeof(tb), msg->text, SCREEN_W - 36, RFONT_SM);
            gfx_rtext(14, y + 19, tb, OB_MUTED, RFONT_SM);
        }
        draw_scrollbar(SCREEN_W - 8, 58, 146, n, vis, off, OB_EMERALD);
    } else {
        draw_cyber_box(12, 66, SCREEN_W - 24, 96, OB_SURF, OB_BDR, OB_EMERALD, 10);
        bool hw = lr && lr->hw_present;
        gfx_rtext_center(SCREEN_W / 2, 84, hw ? "SX1262 RX ACTIVE // US 915" : "SX1262 NOT DETECTED",
                         hw ? OB_EMERALD : OB_CRIMSON, RFONT_MD);
        char st[52];
        snprintf(st, sizeof(st), "%s // NOISE %d dBm",
                 (lr && lr->active_rx_net == LORA_NET_MESHTASTIC) ? "MESHTASTIC 906.875" : "MESHCORE 910.525",
                 (int)(lr ? lr->noise_dbm : -112));
        gfx_rtext_center(SCREEN_W / 2, 110, st, OB_MUTED, RFONT_SM);
        gfx_rtext_center(SCREEN_W / 2, 132, hw ? "TYPE ON KEYBOARD + ENTER TO SEND" : "LORA HARDWARE REQUIRED",
                         OB_GOLD, RFONT_SM);
    }

    bool busy = lr && lr->tx_busy;
    draw_cyber_box(8, SCREEN_H - 32, SCREEN_W - 16, 26, OB_SURF2, OB_EMERALD, OB_CRIMSON, 5);
    char line[112];
    bool cursor_on = ((now_ms / 450) & 1) != 0;
    if (s_chat_len > 0) {
        /* show the tail of the line so the cursor is always visible */
        const char *p = s_chat_buf;
        while (*p && gfx_rtext_w(p, RFONT_SM) > SCREEN_W - 96) p++;
        snprintf(line, sizeof(line), "%s%s", p, cursor_on ? "_" : "");
        gfx_rtext(16, SCREEN_H - 25, line, OB_TEXT, RFONT_SM);
    } else {
        gfx_rtext(16, SCREEN_H - 25, cursor_on ? "> TYPE MESSAGE + ENTER_" : "> TYPE MESSAGE + ENTER", OB_MUTED, RFONT_SM);
    }
    ob_fill(SCREEN_W - 58, SCREEN_H - 29, 46, 20, busy ? OB_AMBER : OB_EMERALD);
    gfx_rtext_center(SCREEN_W - 35, SCREEN_H - 25, busy ? "TX.." : "SEND", OB_BG, RFONT_SM);
}

static void draw_lora_nodes(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "LORA NODES", true, OB_EMERALD);
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "MT:%lu  MC:%lu  DUP:%lu  //  FLOOR %d dBm",
             (unsigned long)(lr ? lr->rx_mt_count : 0),
             (unsigned long)(lr ? lr->rx_mc_count : 0),
             (unsigned long)(lr ? lr->rx_dupes : 0),
             (int)(lr ? lr->noise_dbm : -112));
    draw_cyber_box(8, 32, SCREEN_W - 16, 40, OB_SURF2, OB_EMERALD, OB_EMERALD, 5);
    gfx_rtext_center(SCREEN_W / 2, 36, hdr, OB_EMERALD, RFONT_SM);
    char info[56];
    fit_text(info, sizeof(info), lr ? lr->last_info : "", SCREEN_W - 32, RFONT_SM);
    gfx_rtext_center(SCREEN_W / 2, 54, info, OB_MUTED, RFONT_SM);

    /* most recently heard first */
    int idx[LORA_MAX_NODES];
    int n = 0;
    if (lr) {
        for (int i = 0; i < lr->node_count; i++) {
            int j = n++;
            while (j > 0 && lr->nodes[idx[j - 1]].age_sec > lr->nodes[i].age_sec) { idx[j] = idx[j - 1]; j--; }
            idx[j] = i;
        }
    }
    const int vis = 4;
    int off = clamp_scroll(n, vis);
    for (int r = 0; r < vis && off + r < n; r++) {
        const lora_node_t *nd = &lr->nodes[idx[off + r]];
        int y = 78 + r * 39;
        bool mt = (nd->net == LORA_NET_MESHTASTIC);
        uint16_t nc = mt ? OB_CYAN : OB_GOLD;
        draw_cyber_box(8, y, SCREEN_W - 20, 36, OB_SURF, OB_BDR_DIM, nc, 5);
        ob_fill(14, y + 9, 24, 18, nc);
        gfx_rtext_center(26, y + 11, mt ? "MT" : "MC", OB_BG, RFONT_SM);
        char nm[24];
        fit_text(nm, sizeof(nm), nd->name, 150, RFONT_MD);
        gfx_rtext(46, y + 3, nm, OB_TEXT, RFONT_MD);
        char sub[40], age[8];
        fmt_age(age, sizeof(age), nd->age_sec);
        static const char *ROLE[5] = { "", "CHAT", "RPT", "ROOM", "SENS" };
        snprintf(sub, sizeof(sub), "%s %uhop x%lu %s", age, (unsigned)nd->hops, (unsigned long)nd->pkts,
                 (!mt && nd->role < 5) ? ROLE[nd->role] : "");
        gfx_rtext(46, y + 20, sub, OB_MUTED, RFONT_SM);
        char s[24];
        snprintf(s, sizeof(s), "%ddBm %+ddB", (int)nd->rssi, (int)nd->snr);
        gfx_rtext_right(SCREEN_W - 18, y + 11, s, nc, RFONT_SM);
    }
    draw_scrollbar(SCREEN_W - 8, 78, 154, n, vis, off, OB_EMERALD);
    if (n == 0) {
        gfx_rtext_center(SCREEN_W / 2, 140, "NO LORA NODES HEARD YET", OB_MUTED, RFONT_MD);
    }
}

/* =========================================================================
 * SYSTEM MENU — brand header + selectable settings rows
 * ========================================================================= */
/* screensaver timeout choices (used by the SYSTEM row and the idle check below) */
static const uint8_t  SS_MINUTES[] = { 0, 1, 2, 5, 10 };
#define SS_COUNT ((int)(sizeof(SS_MINUTES) / sizeof(SS_MINUTES[0])))
static uint8_t  s_ss_idx = 3;            /* default 5 min */
static void ss_cycle(int dir);

typedef enum { SYS_AP = 0, SYS_BRIGHT, SYS_AURA, SYS_FLIP, SYS_COLOR, SYS_TOUCH, SYS_SAVER, SYS_CSI, SYS_UPDATE, SYS_SIM, SYS_COUNT } sys_row_t;
#define SYS_ROW_Y0   112
#define SYS_ROW_H    30
#define SYS_ROWS_VIS 4
#define SYS_ARROW_X    (SCREEN_W - 50)
#define SYS_ARROW_W    34
#define SYS_ARROW_H    30
#define SYS_ARROW_UP_Y 38
#define SYS_ARROW_DN_Y 72

static void sys_row_text(sys_row_t r, const rf_state_t *rf, const char **title, char *sub, size_t sn,
                         char *val, size_t vn, uint16_t *col)
{
    *col = OB_CRIMSON;
    switch (r) {
    case SYS_AP: {
        bool ap = rf && rf->ap_running;
        *title = "WEB DECK AP";
        if (rf_scales_ap_pending()) snprintf(sub, sn, "SWITCHING RADIO...");
        else if (ap) snprintf(sub, sn, "%s  //  PASS %s  //  192.168.4.1", rf_scales_ap_ssid(), rf_scales_ap_password());
        else snprintf(sub, sn, "OFF  //  SENTINEL SCANNING");
        snprintf(val, vn, "%s", ap ? "ON" : "OFF");
        *col = ap ? OB_EMERALD : OB_CRIMSON;
        break;
    }
    case SYS_BRIGHT:
        *title = "BRIGHTNESS";
        snprintf(sub, sn, "CLICK = CYCLE  //  < > = FINE");
        snprintf(val, vn, "%u%%", (unsigned)g_cfg.brightness);
        *col = OB_GOLD;
        break;
    case SYS_AURA:
        *title = "LED AURA";
        snprintf(sub, sn, "%s", (BOARD_LED_TYPE == LED_NONE) ? "NO RGB LED ON THIS BOARD" : "RGB LIGHT MODE");
        snprintf(val, vn, "%s", scales_aura_name(g_cfg.aura_mode));
        *col = OB_VIOLET;
        break;
    case SYS_FLIP:
        *title = "ROTATE 180";
        snprintf(sub, sn, "FLIPS SCREEN + TOUCH");
        snprintf(val, vn, "%s", g_cfg.rotation_flip ? "180" : "0");
        *col = OB_CYAN;
        break;
    case SYS_COLOR: {
        static const char *names[] = { "NORMAL", "SWAP R/B", "INVERT", "INV+SWAP" };
        *title = "SCREEN COLORS";
        snprintf(sub, sn, "FIX WRONG OR NEGATIVE COLORS");
        snprintf(val, vn, "%s", names[gfx_color_fix() & 3]);
        *col = OB_GOLD;
        break;
    }
    case SYS_TOUCH:
        *title = "TOUCH CALIBRATE";
        if (input_hal_has_resistive_touch())
            snprintf(sub, sn, "%s", input_hal_touch_calibrated() ? "TAP 4 CROSSES TO REDO" : "NOT CALIBRATED YET");
        else snprintf(sub, sn, "NOT NEEDED ON THIS BOARD");
        snprintf(val, vn, "%s", input_hal_has_resistive_touch() ? "RUN" : "--");
        *col = OB_EMERALD;
        break;
    case SYS_SAVER:
        *title = "SCREENSAVER";
        snprintf(sub, sn, "LOGO + GLYPH RAIN WHEN IDLE");
        if (SS_MINUTES[s_ss_idx]) snprintf(val, vn, "%u MIN", (unsigned)SS_MINUTES[s_ss_idx]);
        else snprintf(val, vn, "OFF");
        *col = OB_VIOLET;
        break;
    case SYS_CSI:
        *title = "CSI SENSITIVITY";
        snprintf(sub, sn, "TRIPWIRE MOTION THRESHOLD");
        snprintf(val, vn, "%u/10", (unsigned)g_cfg.csi_sensitivity);
        *col = OB_CYAN;
        break;
    case SYS_UPDATE: {
        ota_status_t u;
        ota_update_get(&u);
        *title = "FIRMWARE UPDATE";
        *col = OB_EMERALD;
        if (u.msg[0]) snprintf(sub, sn, "%s", u.msg);
        else snprintf(sub, sn, "v%s  //  CHECKS THE OBSIDIA SITE", ota_update_version());
        switch (u.phase) {
        case OTA_NO_WIFI:     snprintf(val, vn, "SETUP"); *col = OB_GOLD; break;
        case OTA_CONNECTING:
        case OTA_CHECKING:    snprintf(val, vn, "..."); break;
        case OTA_AVAILABLE:   snprintf(val, vn, "INSTALL"); *col = OB_GOLD; break;
        case OTA_DOWNLOADING: snprintf(val, vn, "%u%%", (unsigned)u.pct); break;
        case OTA_DONE:        snprintf(val, vn, "DONE"); break;
        case OTA_UP_TO_DATE:  snprintf(val, vn, "LATEST"); break;
        case OTA_FAILED:      snprintf(val, vn, "RETRY"); *col = OB_CRIMSON; break;
        default:              snprintf(val, vn, "CHECK"); break;
        }
        break;
    }
    default:
        *title = "RF DEMO SIMULATOR";
        snprintf(sub, sn, "PREVIEW ALERT SCREENS (25 S)");
        snprintf(val, vn, "%s", rf ? rf_scales_sim_name(rf->sim_mode) : "LIVE");
        *col = OB_AMBER;
        break;
    }
}

static int sys_first_visible(void)
{
    int top = s_sys_sel - (SYS_ROWS_VIS - 1);
    if (top < 0) top = 0;
    if (top > SYS_COUNT - SYS_ROWS_VIS) top = SYS_COUNT - SYS_ROWS_VIS;
    return top;
}

static void draw_system(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SYSTEM", true, OB_CRIMSON);

    draw_cyber_box(8, 32, SCREEN_W - 16, 76, OB_SURF, OB_CRIMSON, OB_RED_GLOW, 10);
    draw_cyber_box(14, 38, 64, 64, OB_INSET, OB_BDR, OB_CRIMSON, 6);
    gfx_blit_a4(14, 38, spr_icon_anubis_lg.w, spr_icon_anubis_lg.h,
                spr_icon_anubis_lg.rgb565, spr_icon_anubis_lg.alpha4);
    gfx_rtext(89, 41, "OBSIDIA", OB_CRIMSON, RFONT_LG);
    gfx_rtext(88, 40, "OBSIDIA", OB_TEXT, RFONT_LG);
    char bver[40];
    snprintf(bver, sizeof(bver), "v%s // %s", ota_update_version(), BOARD_NAME);
    char fitb[48];
    fit_text(fitb, sizeof(fitb), bver, SYS_ARROW_X - 94, RFONT_SM);
    gfx_rtext(88, 66, fitb, OB_GOLD, RFONT_SM);
    char up[48];
    uint32_t upt = rf ? rf->uptime_sec : 0;
    snprintf(up, sizeof(up), "UP %luh%02lum // SD:%s // LORA:%s",
             (unsigned long)(upt / 3600), (unsigned long)((upt / 60) % 60),
             (rf && rf->sd_mounted) ? "OK" : "--", (lr && lr->hw_present) ? "OK" : "--");
    char fitu[48];
    fit_text(fitu, sizeof(fitu), up, SYS_ARROW_X - 94, RFONT_SM);
    gfx_rtext(88, 84, fitu, OB_MUTED, RFONT_SM);

    int top = sys_first_visible();
    /* touch scroll buttons for the settings list */
    for (int b = 0; b < 2; b++) {
        bool can = b == 0 ? top > 0 : top + SYS_ROWS_VIS < SYS_COUNT;
        int by = b == 0 ? SYS_ARROW_UP_Y : SYS_ARROW_DN_Y;
        uint16_t c = can ? OB_CRIMSON : OB_BDR_DIM;
        gfx_fill_round_rect_aa(SYS_ARROW_X, by, SYS_ARROW_W, SYS_ARROW_H, 7, OB_SURF2, 255);
        gfx_round_rect_aa(SYS_ARROW_X, by, SYS_ARROW_W, SYS_ARROW_H, 7, c);
        int cx = SYS_ARROW_X + SYS_ARROW_W / 2, cy = by + SYS_ARROW_H / 2;
        int d = b == 0 ? -1 : 1;
        gfx_thick_line(cx - 7, cy - 3 * d, cx, cy + 4 * d, can ? OB_TEXT : OB_BDR_DIM);
        gfx_thick_line(cx, cy + 4 * d, cx + 7, cy - 3 * d, can ? OB_TEXT : OB_BDR_DIM);
    }
    for (int i = 0; i < SYS_ROWS_VIS; i++) {
        sys_row_t r = (sys_row_t)(top + i);
        int y = SYS_ROW_Y0 + i * SYS_ROW_H;
        const char *title = "";
        char sub[64], val[20];
        uint16_t col;
        sys_row_text(r, rf, &title, sub, sizeof(sub), val, sizeof(val), &col);
        bool sel = ((int)r == s_sys_sel);
        draw_cyber_box(8, y, SCREEN_W - 20, SYS_ROW_H - 3, sel ? OB_SURF2 : OB_SURF,
                       sel ? col : OB_BDR_DIM, sel ? OB_TEXT : col, sel ? 6 : 3);
        if (sel) ob_fill(8, y + 3, 3, SYS_ROW_H - 9, col);
        gfx_rtext(17, y + 1, title, OB_TEXT, RFONT_SM);
        char subf[64];
        fit_text(subf, sizeof(subf), sub, SCREEN_W - 104, RFONT_SM);
        gfx_rtext(17, y + 13, subf, OB_MUTED, RFONT_SM);
        int vw = gfx_rtext_w(val, RFONT_SM) + 12;
        if (vw < 40) vw = 40;
        ob_fill(SCREEN_W - 18 - vw, y + 5, vw, 17, col);
        gfx_rtext_center(SCREEN_W - 18 - vw / 2, y + 7, val, OB_BG, RFONT_SM);
    }
    draw_scrollbar(SCREEN_W - 8, SYS_ROW_Y0, SYS_ROWS_VIS * SYS_ROW_H - 3, SYS_COUNT, SYS_ROWS_VIS, top, OB_CRIMSON);
}

static void sys_activate(sys_row_t r, int dir, uint32_t now_ms)
{
    switch (r) {
    case SYS_AP: {
        if (rf_scales_ap_pending()) return;
        rf_state_t *st = malloc(sizeof(rf_state_t));
        if (!st) return;
        rf_scales_get_state(st);
        bool on = !st->ap_running;
        free(st);
        rf_scales_set_ap(on);
        show_toast(on ? "STARTING WEB AP..." : "BACK TO SENTINEL", now_ms);
        break;
    }
    case SYS_BRIGHT:
        if (dir == 0) g_cfg.brightness = (g_cfg.brightness >= 95) ? 40 : (g_cfg.brightness >= 65) ? 100 : 70;
        else {
            int b = (int)g_cfg.brightness + dir * 10;
            if (b < 15) b = 15;
            if (b > 100) b = 100;
            g_cfg.brightness = (uint8_t)b;
        }
        gfx_apply_config();
        scales_cfg_save(&g_cfg);
        break;
    case SYS_AURA:
        g_cfg.aura_mode = (uint8_t)((g_cfg.aura_mode + (dir < 0 ? AURA_COUNT - 1 : 1)) % AURA_COUNT);
        scales_cfg_save(&g_cfg);
        break;
    case SYS_FLIP:
        g_cfg.rotation_flip ^= 1;
        gfx_apply_config();
        scales_cfg_save(&g_cfg);
        break;
    case SYS_COLOR:
        gfx_cycle_color_fix();
        break;
    case SYS_TOUCH:
        if (input_hal_has_resistive_touch()) obsidia_ui_touch_calibrate(true);
        break;
    case SYS_SAVER:
        ss_cycle(dir);
        break;
    case SYS_CSI: {
        int v = (int)g_cfg.csi_sensitivity + (dir < 0 ? -1 : 1);
        if (v > 10) v = (dir == 0) ? 1 : 10;
        if (v < 1) v = 1;
        g_cfg.csi_sensitivity = (uint8_t)v;
        scales_cfg_save(&g_cfg);
        break;
    }
    case SYS_UPDATE: {
        if (ota_update_busy()) { show_toast("UPDATE ALREADY RUNNING", now_ms); break; }
        if (!ota_update_has_wifi()) { show_toast("SAVE HOME WI-FI IN THE WEB CONSOLE", now_ms); break; }
        ota_status_t u;
        ota_update_get(&u);
        if (u.phase == OTA_AVAILABLE) { ota_update_install(); show_toast("DOWNLOADING UPDATE...", now_ms); }
        else { ota_update_check(); show_toast("CHECKING FOR AN UPDATE...", now_ms); }
        break;
    }
    default:
        rf_scales_cycle_sim();
        break;
    }
}

/* While a new version downloads: a progress card over everything, so nobody pulls the plug */
static void draw_ota_overlay(void)
{
    ota_status_t u;
    ota_update_get(&u);
    if (u.phase != OTA_DOWNLOADING && u.phase != OTA_DONE) return;
    int w = SCREEN_W - 60, h = 118, x = 30, y = (SCREEN_H - h) / 2;
    gfx_fill_round_rect_aa(x - 6, y - 6, w + 12, h + 12, 16, OB_BG, 255);
    draw_cyber_box(x, y, w, h, OB_SURF2, OB_EMERALD, OB_EMERALD, 12);
    char t[40];
    snprintf(t, sizeof(t), "UPDATING TO v%s", u.latest[0] ? u.latest : "?");
    gfx_rtext_center(SCREEN_W / 2, y + 12, t, OB_EMERALD, RFONT_MD);
    draw_led_bar(x + 18, y + 48, w - 36, 16, u.pct, OB_EMERALD);
    char p[24];
    snprintf(p, sizeof(p), "%u%%", (unsigned)u.pct);
    gfx_rtext_center(SCREEN_W / 2, y + 70, u.phase == OTA_DONE ? "RESTARTING..." : p, OB_TEXT, RFONT_MD);
    gfx_rtext_center(SCREEN_W / 2, y + 94, "KEEP IT POWERED", OB_GOLD, RFONT_SM);
}

/* =========================================================================
 * FRAME CALLBACK & PUBLIC API
 * ========================================================================= */
typedef struct {
    const rf_state_t   *rf;
    const freq_state_t *fq;
    const lora_state_t *lr;
    uint32_t            now_ms;
} render_ctx_t;

static bool in_chat(void) { return s_lvl == LVL_ACTIVE_TOOL && s_pil == PIL_LORA && s_tool == 0; }

static void render_cb(void *arg)
{
    render_ctx_t *c = (render_ctx_t *)arg;
    gfx_clear(OB_BG);

    draw_hieroglyph_rain(c->now_ms, pillar_accent(s_pil), (s_lvl == LVL_ACTIVE_TOOL));

    if (s_lvl == LVL_HOME) {
        draw_home_carousel(c->rf, c->fq, c->lr);
    } else if (s_lvl == LVL_TOOL_CAROUSEL) {
        draw_tool_carousel(c->rf, c->lr);
    } else if (s_find) {
        draw_signal_finder(c->rf, c->lr, c->now_ms);
    } else {
        if (s_pil == PIL_BLUE) {
            if (s_tool == 0) draw_surveillance(c->rf, c->lr);
            else if (s_tool == 1) draw_wifi_ids(c->rf, c->lr);
            else if (s_tool == 2) draw_drone_rf(c->rf, c->lr);
            else if (s_tool == 3) draw_csi_tripwire(c->rf, c->lr);
            else if (s_tool == 4) draw_home_guard(c->rf, c->lr, c->now_ms);
            else if (s_tool == 5) draw_watch(c->rf, c->lr, c->now_ms);
            else draw_mesh_scan(c->rf, c->lr, c->now_ms);
        } else if (s_pil == PIL_RED) {
            if (s_tool == 0) draw_wifi_recon(c->rf, c->lr);
            else if (s_tool == 1) draw_probe_osint(c->rf, c->lr);
            else if (s_tool == 2) draw_lab_beacon(c->rf, c->lr);
            else draw_security(c->rf, c->lr);
        } else if (s_pil == PIL_AUDIO) {
            if (s_tool == 0) draw_dj_trackid(c->rf, c->fq, c->lr);
            else if (s_tool == 1) draw_dj_deck(c->rf, c->fq, c->lr);
            else if (s_tool == 2) draw_dj_scales(c->rf, c->fq, c->lr);
            else draw_dj_spectrum(c->rf, c->fq, c->lr);
        } else if (s_pil == PIL_LORA) {
            if (s_tool == 0) draw_lora_chat(c->rf, c->lr, c->now_ms);
            else draw_lora_nodes(c->rf, c->lr);
        } else {
            draw_system(c->rf, c->lr);
        }
    }
    draw_ota_overlay();

    if (c->now_ms < s_toast_until && s_toast[0]) {
        /* keep the toast clear of the chat input bar */
        int ty = in_chat() ? 58 : SCREEN_H - 36;
        draw_cyber_box(50, ty, SCREEN_W - 100, 26, OB_SURF2, OB_CRIMSON, OB_GOLD, 6);
        gfx_rtext_center(SCREEN_W / 2, ty + 7, s_toast, OB_GOLD, RFONT_SM);
    }
}

/* ---- screensaver: logo over glyph rain after a stretch with no input ---- */
static bool     s_ss_on = false;
static uint32_t s_last_input_ms = 0;

static void ss_load(void)
{
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READONLY, &h) != ESP_OK) return;
    uint8_t v;
    if (nvs_get_u8(h, "ssaver", &v) == ESP_OK && v < SS_COUNT) s_ss_idx = v;
    nvs_close(h);
}

static void ss_cycle(int dir)
{
    s_ss_idx = (uint8_t)((s_ss_idx + (dir < 0 ? SS_COUNT - 1 : 1)) % SS_COUNT);
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "ssaver", s_ss_idx);
        nvs_commit(h);
        nvs_close(h);
    }
}

static void ss_cb(void *arg)
{
    uint32_t now_ms = *(const uint32_t *)arg;
    gfx_clear(OB_BG);
    draw_hieroglyph_rain(now_ms, OB_GOLD, false);
    /* centred and still (the glyph rain keeps the screen moving). The head art sits
     * about 4 px right of centre inside the 240 px splash, so nudge it back. */
    int x = (SCREEN_W - OBSIDIA_SPLASH_W) / 2 - 4;
    int y = 2;
    gfx_blit_scan(x, y, OBSIDIA_SPLASH_W, OBSIDIA_SPLASH_H, obsidia_splash_rgb, OBSIDIA_SPLASH_H, 0);
    int cx = SCREEN_W / 2;
    gfx_rtext_center(cx + 1, 173, "OBSIDIA", OB_CRIMSON, RFONT_LG);
    gfx_rtext_center(cx,     172, "OBSIDIA", OB_TEXT, RFONT_LG);
    uint8_t pulse = (uint8_t)(128 + 127 * sinf((float)(now_ms % 2400U) / 2400.0f * 6.2831853f));
    gfx_rtext_center(cx, 204, "TOUCH OR PRESS ANY KEY", gfx_lerp_col(OB_BG, OB_GOLD, pulse), RFONT_SM);
}

static void ss_wake(void)
{
    s_ss_on = false;
    gfx_set_backlight(g_cfg.brightness);
}

/* An alert counts as input: wake the screen and restart the idle time */
static void ss_wake_for_alert(void)
{
    if (s_ss_on) ss_wake();
    s_last_input_ms = (uint32_t)(esp_timer_get_time() / 1000LL);
}

void obsidia_ui_init(void)
{
    ss_load();
    s_lvl = LVL_HOME;
    s_pil = PIL_BLUE;
    s_tool = 0;
    s_scroll = 0;
    s_sys_sel = 0;
    s_chat_len = 0;
    s_chat_buf[0] = '\0';
}

uint8_t obsidia_ui_active_pillar(void)
{
    /* LED aura convention: 0 = home/neutral, 1 = Blue (cyan), 2 = Audio (beat), 3 = Red (crimson) */
    if (s_lvl == LVL_HOME && s_pil == PIL_SYSTEM) return 0;
    switch (s_pil) {
    case PIL_BLUE:  return 1;
    case PIL_AUDIO: return 2;
    case PIL_RED:   return 3;
    default:        return 0;
    }
}

static void boot_cb(void *arg)
{
    int step = *(int *)arg;
    gfx_clear(OB_BG);

    draw_hieroglyph_rain((uint32_t)step * 75U, OB_CRIMSON, true);

    int reveal = (step * OBSIDIA_SPLASH_H) / 14;
    if (reveal > OBSIDIA_SPLASH_H) reveal = OBSIDIA_SPLASH_H;
    int glitch = (step < 14) ? ((step & 1) ? 3 : -2) : 0;
    gfx_blit_scan((SCREEN_W - OBSIDIA_SPLASH_W) / 2, 2,
                  OBSIDIA_SPLASH_W, OBSIDIA_SPLASH_H,
                  obsidia_splash_rgb, reveal, glitch);

    if (step >= 6) {
        gfx_rtext_center(SCREEN_W / 2 + 1, 173, "OBSIDIA", OB_CRIMSON, RFONT_LG);
        gfx_rtext_center(SCREEN_W / 2,     172, "OBSIDIA", OB_TEXT, RFONT_LG);
    }
    if (step >= 10) {
        gfx_rtext_center(SCREEN_W / 2, 200, "BLUE  //  RED  //  AUDIO  //  LORA", OB_GOLD, RFONT_SM);
    }

    int pw = (step * 180) / 22;
    if (pw > 180) pw = 180;
    ob_fill(SCREEN_W / 2 - 90, 222, 180, 6, OB_SURF2);
    if (pw > 4) {
        ob_fill(SCREEN_W / 2 - 90, 222, pw, 6,
                      gfx_lerp_col(OB_CRIMSON, OB_GOLD, (uint8_t)(pw * 255 / 180)));
    }
}

/* ---- resistive touch calibration ---- */
typedef struct { int step; int tx, ty; const char *msg; uint16_t msg_col; int rx, ry, z; bool down; int secs; } tcal_view_t;

static void tcal_cb(void *arg)
{
    const tcal_view_t *v = (const tcal_view_t *)arg;
    gfx_clear(OB_BG);
    gfx_rtext_center(SCREEN_W / 2, 74, "TOUCH CALIBRATION", OB_CYAN, RFONT_MD);
    char line[56];
    if (v->step < 4) snprintf(line, sizeof(line), "TAP THE CENTRE OF THE CROSS  (%d/4)", v->step + 1);
    else snprintf(line, sizeof(line), "SAVED");
    gfx_rtext_center(SCREEN_W / 2, 100, line, OB_TEXT, RFONT_SM);
    gfx_rtext_center(SCREEN_W / 2, 120, "USE A STYLUS OR FINGERNAIL", OB_MUTED, RFONT_SM);
    if (v->msg) gfx_rtext_center(SCREEN_W / 2, 150, v->msg, v->msg_col, RFONT_SM);
    if (v->step < 4) {
        char raw[64];
        snprintf(raw, sizeof(raw), "%s  X %d  Y %d  P %d  //  %ds", v->down ? "PRESSED" : "WAITING",
                 v->rx, v->ry, v->z, v->secs);
        gfx_rtext_center(SCREEN_W / 2, 176, raw, v->down ? OB_EMERALD : OB_MUTED, RFONT_SM);
    }
    if (v->step < 4) {
        gfx_hline(v->tx - 14, v->ty, 29, OB_GOLD);
        gfx_vline(v->tx, v->ty - 14, 29, OB_GOLD);
        gfx_circle(v->tx, v->ty, 8, OB_CRIMSON);
        gfx_circle(v->tx, v->ty, 9, OB_CRIMSON);
    }
}

static void tcal_wait_release(void)
{
    uint16_t rx, ry;
    int quiet = 0;
    while (quiet < 12) {                  /* ~120 ms with no press */
        quiet = input_hal_touch_raw(&rx, &ry) ? 0 : quiet + 1;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/* Waits up to timeout_ms for a steady press; returns its averaged raw position.
 * Redraws the cross with live raw readings so a dead or odd panel is easy to spot. */
static bool tcal_wait_press(tcal_view_t *v, uint16_t *ox, uint16_t *oy, uint32_t timeout_ms)
{
    uint32_t t0 = (uint32_t)(esp_timer_get_time() / 1000), last_draw = 0;
    uint32_t sx = 0, sy = 0;
    int n = 0, miss = 0;
    for (;;) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        if (now - t0 >= timeout_ms) return false;
        uint16_t rx, ry;
        bool down = input_hal_touch_raw(&rx, &ry);
        if (down) {
            miss = 0;
            if (n >= 3 && (abs((int)rx - (int)(sx / n)) > 300 || abs((int)ry - (int)(sy / n)) > 300)) {
                sx = sy = 0; n = 0;       /* stylus slid: start over */
            }
            sx += rx; sy += ry; n++;
            v->rx = rx; v->ry = ry;
            if (n >= 6) { *ox = (uint16_t)(sx / n); *oy = (uint16_t)(sy / n); return true; }
        } else if (++miss >= 4) {         /* a few dropped reads are normal on resistive panels */
            sx = sy = 0; n = 0;
        }
        v->down = down;
        v->z = input_hal_touch_last_z();
        if (now - last_draw >= 120) {
            v->secs = (int)((timeout_ms - (now - t0)) / 1000);
            gfx_render_frame(tcal_cb, v);
            last_draw = now;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

bool obsidia_ui_touch_calibrate(bool force)
{
    if (!input_hal_has_resistive_touch()) return false;
    if (!force && input_hal_touch_calibrated()) {
        bool boot_held = (PIN_BTN_A >= 0) && gpio_get_level(PIN_BTN_A) == 0;
        if (!boot_held) return false;
    }
    const int m = TOUCH_CAL_MARGIN;
    const int tx[4] = { m, SCREEN_W - 1 - m, SCREEN_W - 1 - m, m };
    const int ty[4] = { m, m, SCREEN_H - 1 - m, SCREEN_H - 1 - m };
    const char *msg = NULL;
    uint16_t col = OB_AMBER;

    for (int attempt = 0; attempt < 3; attempt++) {
        uint16_t rx[4], ry[4];
        int got = 0;
        tcal_wait_release();
        for (; got < 4; got++) {
            tcal_view_t v = { got, tx[got], ty[got], msg, col, 0, 0, 0, false, 0 };
            /* 30 s for the first cross (so a board left alone still boots), 20 s after */
            if (!tcal_wait_press(&v, &rx[got], &ry[got], got == 0 ? 30000 : 20000)) break;
            tcal_wait_release();
        }
        if (got < 4) return false;                    /* timed out: keep what we had */

        /* Screen x follows whichever raw axis changes most between the left and right crosses */
        int dxr = abs(((int)rx[1] + rx[2]) - ((int)rx[0] + rx[3]));
        int dyr = abs(((int)ry[1] + ry[2]) - ((int)ry[0] + ry[3]));
        bool swap = dyr > dxr;
        const uint16_t *ax = swap ? ry : rx, *ay = swap ? rx : ry;
        int xa = (ax[0] + ax[3]) / 2, xb = (ax[1] + ax[2]) / 2;   /* left, right */
        int ya = (ay[0] + ay[1]) / 2, yb = (ay[2] + ay[3]) / 2;   /* top, bottom */
        if (g_cfg.rotation_flip) {        /* crosses were drawn rotated: store unrotated */
            int t = xa; xa = xb; xb = t;
            t = ya; ya = yb; yb = t;
        }
        if (abs(xb - xa) < 600 || abs(yb - ya) < 600) {
            msg = "THAT DID NOT LINE UP, LET'S TRY AGAIN";
            col = OB_AMBER;
            continue;
        }
        input_hal_touch_set_cal((int16_t)xa, (int16_t)xb, (int16_t)ya, (int16_t)yb, swap);
        tcal_view_t v = { 4, 0, 0, "TOUCH IS READY", OB_EMERALD, 0, 0, 0, false, 0 };
        gfx_render_frame(tcal_cb, &v);
        vTaskDelay(pdMS_TO_TICKS(700));
        return true;
    }
    return false;
}

void obsidia_ui_play_boot(void)
{
    for (int i = 1; i <= 22; i++) {
        gfx_render_frame(boot_cb, &i);
        vTaskDelay(pdMS_TO_TICKS(40));
    }
    vTaskDelay(pdMS_TO_TICKS(450));
}

static void send_chat(uint32_t now_ms)
{
    if (s_chat_len == 0) return;
    esp_err_t e = lora_mesh_send_text(s_chat_buf);
    if (e == ESP_OK) {
        s_chat_len = 0; s_chat_buf[0] = '\0';
        s_scroll = 0;
        show_toast("LORA TX QUEUED", now_ms);
    } else {
        show_toast(e == ESP_ERR_INVALID_STATE ? "RADIO BUSY / OFF" : "TX FAILED", now_ms);
    }
}

static bool is_find_list(void)
{
    return (s_pil == PIL_BLUE && (s_tool == 0 || s_tool == 1 || s_tool == 2 || s_tool == 4)) ||
           (s_pil == PIL_RED && (s_tool == 0 || s_tool == 3));
}

static void enter_level(ui_level_t lvl)
{
    find_close();
    s_rows_n = 0;          /* targets belong to the screen that drew them */
    s_lvl = lvl;
    s_scroll = 0;
    if (lvl == LVL_ACTIVE_TOOL && s_pil == PIL_SYSTEM) s_sys_sel = 0;
}

/* Signal Finder actions */
static void finder_toggle_watch(uint32_t now_ms)
{
    if (watching(s_find_t.mac)) { watch_stop(); show_toast("WATCH STOPPED", now_ms); }
    else { watch_start(&s_find_t, now_ms); show_toast("WATCHING: CHECK EVERY 30 S", now_ms); }
}

static void finder_set_home(uint32_t now_ms)
{
    if (!finder_can_home()) { show_toast("PICK A NAMED WI-FI NETWORK", now_ms); return; }
    show_toast(rf_scales_home_set(s_find_t.mac) ? "SAVED AS HOME" : "NOT IN THE LATEST SURVEY", now_ms);
}

static void watch_toggle_pause(uint32_t now_ms)
{
    if (!s_w_on) { show_toast("NOTHING WATCHED YET", now_ms); return; }
    s_w_paused = !s_w_paused;
    if (!s_w_paused) { s_w_last_check = now_ms; s_w_next = now_ms + WATCH_MS; }
    show_toast(s_w_paused ? "WATCH PAUSED" : "WATCH RESUMED", now_ms);
}

static void trigger_open(uint32_t now_ms)
{
    if (s_lvl == LVL_HOME) {
        s_tool = 0;
        enter_level((s_pil == PIL_SYSTEM) ? LVL_ACTIVE_TOOL : LVL_TOOL_CAROUSEL);
    } else if (s_lvl == LVL_TOOL_CAROUSEL) {
        enter_level(LVL_ACTIVE_TOOL);
    } else if (s_find) {
        finder_toggle_watch(now_ms);
    } else if (s_pil == PIL_BLUE && s_tool == 5) {
        watch_toggle_pause(now_ms);
    } else if (is_find_list()) {
        if (s_rows_n > 0) find_open(&s_rows[0]);
        else show_toast("NOTHING TO FIND YET", now_ms);
    } else {
        if (s_pil == PIL_BLUE && s_tool == 3) {
            rf_scales_csi_toggle();
            show_toast("TRIPWIRE TOGGLED", now_ms);
        } else if (s_pil == PIL_RED && s_tool == 2) {
            rf_scales_toggle_beacon_lab();
            show_toast("LAB BEACON TOGGLED", now_ms);
        } else if (s_pil == PIL_AUDIO && s_tool == 0) {
            freq_tag_trackid();
            freq_state_t *fq = malloc(sizeof(freq_state_t));
            if (fq) {
                freq_engine_get_state(fq);
                char cname[28] = {0};
                if (sd_store_save_track_clip(fq, cname, sizeof(cname))) {
                    char msg[40];
                    snprintf(msg, sizeof(msg), "SAVED: %s", cname);
                    freq_set_last_id_status(msg, cname);
                    show_toast(msg, now_ms);
                } else {
                    char msg[40];
                    snprintf(msg, sizeof(msg), "LOGGED: %u.%u BPM %s",
                             fq->bpm_x10 / 10, fq->bpm_x10 % 10, freq_camelot_code(fq->camelot_idx));
                    freq_set_last_id_status(msg, NULL);
                    show_toast("TRACK TAGGED", now_ms);
                }
                free(fq);
            }
        } else if (s_pil == PIL_AUDIO && s_tool == 1) {
            freq_tap_tempo();
        } else if (s_pil == PIL_AUDIO && s_tool == 2) {
            freq_cycle_scale_mode();
            show_toast("SCALE CHANGED", now_ms);
        } else if (s_pil == PIL_LORA && s_tool == 0) {
            if (s_chat_len > 0) send_chat(now_ms);
            else lora_mesh_cycle_mode();
        } else if (s_pil == PIL_SYSTEM) {
            sys_activate((sys_row_t)s_sys_sel, 0, now_ms);
        }
    }
}

static void trigger_back(void)
{
    if (s_find) { find_close(); return; }
    if (s_lvl == LVL_ACTIVE_TOOL) {
        enter_level((s_pil == PIL_SYSTEM) ? LVL_HOME : LVL_TOOL_CAROUSEL);
    } else if (s_lvl == LVL_TOOL_CAROUSEL) {
        enter_level(LVL_HOME);
    }
}

static void nav_lr(int dir, uint32_t now_ms)
{
    if (s_find) return;
    if (s_lvl == LVL_HOME) {
        s_pil = (s_pil + PIL_COUNT + dir) % PIL_COUNT;
    } else if (s_lvl == LVL_TOOL_CAROUSEL) {
        int n = tool_count_for(s_pil);
        s_tool = (s_tool + n + dir) % n;
    } else if (s_pil == PIL_AUDIO && s_tool == 1) {
        freq_step_target_bpm(dir);                 /* adjust CDJ pitch target BPM */
    } else if (s_pil == PIL_AUDIO && s_tool == 2) {
        freq_step_key(dir);                        /* manual Camelot key override */
    } else if (s_pil == PIL_SYSTEM) {
        sys_activate((sys_row_t)s_sys_sel, dir, now_ms);
    } else if (s_pil == PIL_LORA && s_tool == 0 && s_chat_len == 0) {
        lora_mesh_cycle_mode();
    }
}

/* Vertical navigation: scroll lists / move SYSTEM cursor; up at the top goes back. */
static void nav_ud(int dir, uint32_t now_ms)
{
    if (s_lvl != LVL_ACTIVE_TOOL) {
        if (dir > 0) trigger_open(now_ms);
        else trigger_back();
        return;
    }
    if (s_find) { if (dir < 0) trigger_back(); return; }
    if (s_pil == PIL_SYSTEM) {
        if (dir < 0 && s_sys_sel == 0) { trigger_back(); return; }
        s_sys_sel += dir;
        if (s_sys_sel < 0) s_sys_sel = 0;
        if (s_sys_sel >= SYS_COUNT) s_sys_sel = SYS_COUNT - 1;
        return;
    }
    if (dir < 0 && s_scroll == 0) { trigger_back(); return; }
    s_scroll += dir;   /* clamped against the list length at render time */
    if (s_scroll < 0) s_scroll = 0;
}

void obsidia_ui_handle_input(const input_event_t *ev)
{
    if (!ev) return;
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000LL);
    s_last_input_ms = now_ms;
    if (s_ss_on) { ss_wake(); return; }   /* the waking tap or press does nothing else */

    if (ev->type == IN_KEY && in_chat()) {
        char k = ev->key;
        if (k == '\r' || k == '\n') { send_chat(now_ms); return; }
        if (k == 0x08 || k == 0x7F) {
            if (s_chat_len > 0) s_chat_buf[--s_chat_len] = '\0';
            else trigger_back();
            return;
        }
        if (k == 0x1B) { trigger_back(); return; }
        if (k >= 0x20 && k <= 0x7E && s_chat_len < (int)sizeof(s_chat_buf) - 1) {
            s_chat_buf[s_chat_len++] = k;
            s_chat_buf[s_chat_len] = '\0';
            return;
        }
        return;
    }

    switch (ev->type) {
    case IN_NEXT: case IN_SWIPE_LEFT:  nav_lr(+1, now_ms); break;
    case IN_PREV: case IN_SWIPE_RIGHT: nav_lr(-1, now_ms); break;
    case IN_DOWN:   nav_ud(+1, now_ms); break;
    case IN_UP:     nav_ud(-1, now_ms); break;
    case IN_ACTION: trigger_open(now_ms); break;
    case IN_HOME:   trigger_back(); break;
    case IN_KEY: {
        char k = ev->key;
        if (k == '\r' || k == '\n' || k == ' ') trigger_open(now_ms);
        else if (k == 0x08 || k == 0x1B || k == 'q') trigger_back();
        else if (k == 'd' || k == '.') nav_lr(+1, now_ms);
        else if (k == 'a' || k == ',') nav_lr(-1, now_ms);
        else if (k == 's') nav_ud(+1, now_ms);
        else if (k == 'w') nav_ud(-1, now_ms);
        else if (k >= '1' && k <= '5') { s_pil = k - '1'; enter_level(LVL_HOME); }
        else if (k == 'h' && s_find) finder_set_home(now_ms);
        else if (k == 't' && s_lvl == LVL_ACTIVE_TOOL && s_pil == PIL_BLUE && s_tool == 4 && s_rows_n > 0) {
            rf_scales_home_trust(s_rows[0].mac);
            show_toast("TRUSTED", now_ms);
        }
        break;
    }
    case IN_TAP: {
        int x = ev->x, y = ev->y;
        if (s_lvl != LVL_HOME && x < 72 && y < 32) { trigger_back(); return; }
        if (s_lvl == LVL_HOME || s_lvl == LVL_TOOL_CAROUSEL) {
            if (x < 34) nav_lr(-1, now_ms);
            else if (x > SCREEN_W - 34) nav_lr(+1, now_ms);
            else if (y >= 34) trigger_open(now_ms);
            return;
        }
        if (s_pil == PIL_LORA && s_tool == 0) {
            if (y >= 28 && y <= 58) {
                if (x < 58) lora_mesh_set_mode(LORA_MODE_BOTH);
                else if (x < 150) lora_mesh_set_mode(LORA_MODE_MESHTASTIC);
                else if (x < 234) lora_mesh_set_mode(LORA_MODE_MESHCORE);
                else lora_mesh_set_mode(LORA_MODE_OFF);
                return;
            }
            if (y >= SCREEN_H - 38 && x >= SCREEN_W - 64) send_chat(now_ms);
            return;  /* tapping the message list does nothing (no accidental mode cycling) */
        }
        if (s_pil == PIL_SYSTEM) {
            if (x >= SYS_ARROW_X - 6 && y >= SYS_ARROW_UP_Y - 4 && y < SYS_ROW_Y0) {
                int top = sys_first_visible();
                if (y < SYS_ARROW_DN_Y - 2) {             /* up: select the row above the view */
                    int sel = (s_sys_sel < top ? s_sys_sel : top) - 1;
                    s_sys_sel = sel < 0 ? 0 : sel;
                } else {                                   /* down: the row below the view */
                    int bottom = top + SYS_ROWS_VIS - 1;
                    int sel = (s_sys_sel > bottom ? s_sys_sel : bottom) + 1;
                    s_sys_sel = sel >= SYS_COUNT ? SYS_COUNT - 1 : sel;
                }
                return;
            }
            if (y >= SYS_ROW_Y0 && y < SYS_ROW_Y0 + SYS_ROWS_VIS * SYS_ROW_H) {
                int row = sys_first_visible() + (y - SYS_ROW_Y0) / SYS_ROW_H;
                if (row >= 0 && row < SYS_COUNT) {
                    s_sys_sel = row;
                    sys_activate((sys_row_t)row, 0, now_ms);
                }
            }
            return;
        }
        if (s_pil == PIL_BLUE && s_tool == 3) {
            if (y < 74) trigger_open(now_ms);           /* ARM / DISARM button row */
            return;
        }
        if (s_pil == PIL_RED && s_tool == 2) {
            if (y >= 178) trigger_open(now_ms);         /* big action button */
            return;
        }
        if (s_pil == PIL_AUDIO && s_tool == 0) {
            if (y >= 190) trigger_open(now_ms);         /* 1-tap TrackID + WAV clip */
            return;
        }
        if (s_pil == PIL_AUDIO && s_tool == 1) {
            if (y >= 106 && y <= 146) {
                if (x < 82) { freq_tap_tempo(); return; }
                if (x < 156) { freq_toggle_half_double(); show_toast("1/2x / 2x BPM", now_ms); return; }
                if (x < 210) { freq_step_target_bpm(-1); return; }
                if (x > 266) { freq_step_target_bpm(+1); return; }
            }
            freq_tap_tempo();
            return;
        }
        if (s_pil == PIL_AUDIO && s_tool == 2) {
            if (y >= 34 && y <= 88) {
                if (x < 50) { freq_step_key(-1); return; }
                if (x >= 130 && x <= 174) { freq_step_key(+1); return; }
            }
            if (y >= 90 && y <= 124) { freq_cycle_scale_mode(); return; }
            freq_step_key(+1);
            return;
        }
        if (s_find) {                                   /* back button handled above */
            if (y >= BTN_Y - 4) {
                if (x < SCREEN_W / 2) finder_toggle_watch(now_ms);
                else finder_set_home(now_ms);
            }
            return;
        }
        if (s_pil == PIL_BLUE && s_tool == 5) {         /* WATCH: pause / stop */
            if (y >= BTN_Y - 4 && s_w_on) {
                if (x < SCREEN_W / 2) watch_toggle_pause(now_ms);
                else { watch_stop(); show_toast("WATCH STOPPED", now_ms); }
            }
            return;
        }
        if (s_pil == PIL_BLUE && s_tool == 4) {         /* HOME GUARD: forget / trust */
            if (x >= SCREEN_W - 96 && y >= 34 && y <= 64) {
                rf_scales_home_clear();
                show_toast("HOME FORGOTTEN", now_ms);
                return;
            }
            if (x >= SCREEN_W - 90 && y >= HG_ROW_Y0) {
                int row = (y - HG_ROW_Y0) / HG_ROW_H;
                if (row >= 0 && row < s_rows_n) {
                    rf_scales_home_trust(s_rows[row].mac);
                    show_toast("TRUSTED: WON'T WARN AGAIN", now_ms);
                    return;
                }
            }
        }
        /* list screens: tap a row to find it, tap the right edge to page */
        if (is_find_list() && x < SCREEN_W - 24 && s_rows_h > 0 && y >= s_rows_y0) {
            int row = (y - s_rows_y0) / s_rows_h;
            if (row >= 0 && row < s_rows_n) { find_open(&s_rows[row]); return; }
        }
        nav_ud(y > SCREEN_H / 2 ? +1 : -1, now_ms);
        break;
    }
    default:
        break;
    }
}

void obsidia_ui_render(const rf_state_t *rf, const freq_state_t *fq,
                       const lora_state_t *lr, uint32_t now_ms)
{
    watch_tick(rf, now_ms);
    static uint8_t hg_prev = 0;
    if (rf && rf->hg_count > hg_prev) { ss_wake_for_alert(); show_toast("HOME GUARD WARNING", now_ms); }
    if (rf) hg_prev = rf->hg_count;
    uint32_t ss_ms = (uint32_t)SS_MINUTES[s_ss_idx] * 60000U;
    /* Signed: handle_input stamps its own clock, which can be a few ms ahead of the
     * now_ms the main loop passes in here. Unsigned, that wrapped to ~49 days and
     * started the screensaver on the very next frame after every touch. */
    if (!s_ss_on && ss_ms && (int32_t)(now_ms - s_last_input_ms) >= (int32_t)ss_ms) {
        s_ss_on = true;
        uint8_t dim = (uint8_t)(g_cfg.brightness / 2);
        gfx_set_backlight(dim < 15 ? 15 : dim);
    }
    if (s_ss_on) {
        find_sample(rf);
        gfx_render_frame(ss_cb, &now_ms);
        return;
    }
    render_ctx_t ctx = { rf, fq, lr, now_ms };
    find_sample(rf);
    gfx_render_frame(render_cb, &ctx);
}
