#include "obsidia_ui.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"
#include "obsidia_assets.h"
#include "scales_cfg.h"
#include "sd_store.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* OBSIDIA v2.2 Cyber-Hacker Red & Black High-Contrast Palette (RGB565) */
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
static char        s_chat_buf[48] = {0};
static int         s_chat_len = 0;
static uint32_t    s_toast_until = 0;
static char        s_toast[48] = {0};

static int tool_count_for(int pil)
{
    switch (pil) {
    case PIL_BLUE:   return 4;
    case PIL_RED:    return 3;
    case PIL_AUDIO:  return 3;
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

/* Sharp cyber-hacker HUD box with glowing corner brackets (translucent obsidian glass) */
static void draw_cyber_box(int x, int y, int w, int h, uint16_t fill, uint16_t bdr, uint16_t bracket_col, int clen)
{
    if (fill == OB_SURF) {
        gfx_fill_rect_a(x, y, w, h, fill, 198);
    } else if (fill == OB_SURF2) {
        gfx_fill_rect_a(x, y, w, h, fill, 224);
    } else {
        gfx_fill_rect(x, y, w, h, fill);
    }
    gfx_rect(x, y, w, h, bdr);
    if (clen > 0) {
        /* 4 sharp glowing HUD corner brackets */
        gfx_hline(x, y, clen, bracket_col);
        gfx_vline(x, y, clen, bracket_col);
        gfx_hline(x, y + 1, clen - 2, bracket_col);

        gfx_hline(x + w - clen, y, clen, bracket_col);
        gfx_vline(x + w - 1, y, clen, bracket_col);
        gfx_hline(x + w - clen + 2, y + 1, clen - 2, bracket_col);

        gfx_hline(x, y + h - 1, clen, bracket_col);
        gfx_vline(x, y + h - clen, clen, bracket_col);

        gfx_hline(x + w - clen, y + h - 1, clen, bracket_col);
        gfx_vline(x + w - 1, y + h - clen, clen, bracket_col);
    }
}

/* Sharp segmented LED bar meter */
static void draw_led_bar(int x, int y, int w, int h, int pct, uint16_t col)
{
    int segs = 10;
    int sw = (w - (segs - 1) * 2) / segs;
    if (sw < 3) sw = 3;
    int lit = (pct * segs + 50) / 100;
    for (int i = 0; i < segs; i++) {
        int sx = x + i * (sw + 2);
        uint16_t sc = (i < lit) ? col : OB_BDR_DIM;
        gfx_fill_rect(sx, y, sw, h, sc);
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

        rx -= 28;
        draw_cyber_box(rx, 5, 24, 16, OB_INSET, OB_CYAN, OB_CYAN, 3);
        gfx_rtext_center(rx + 12, 7, "BT", OB_CYAN, RFONT_SM);
    } else {
        /* Crisp live status pulse bar on right */
        gfx_fill_rect(SCREEN_W - 18, 8, 10, 10, accent);
        gfx_rect(SCREEN_W - 20, 6, 14, 14, OB_CRIMSON);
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
            gfx_fill_rect(cx - 8, y - 2, 16, 4, accent);
        } else {
            gfx_fill_rect(cx - 4, y - 1, 8, 2, OB_DIM);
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
    gfx_fill_rect(cx + 18, cy, cw - 36, 3, acc);
    /* Subtle brand crimson accent ticks on left/right edges */
    gfx_vline(cx, cy + 28, 24, OB_CRIMSON);
    gfx_vline(cx + cw - 1, cy + 28, 24, OB_CRIMSON);

    const obsidia_sprite_t *spr = &spr_icon_blue;
    const char *sub = "ANTI-SURVEILLANCE // DEFENSE";
    const char *cta = "[ OPEN BLUE TEAM ]";
    char v0[14] = "0", v1[14] = "0", v2[14] = "LIVE";
    char l0[14] = "ALERTS", l1[14] = "BLE", l2[14] = "IDS";
    uint16_t c0 = OB_CRIMSON, c1 = OB_CYAN, c2 = OB_EMERALD;

    if (s_pil == PIL_BLUE) {
        spr = &spr_icon_blue;
        sub = "ANTI-SURVEILLANCE // DEFENSE";
        cta = "[ OPEN BLUE TEAM ]";
        int alerts = (rf ? (rf->ble_trackers + rf->twin_anom + (rf->deauth_pps > 0 ? 1 : 0)) : 0);
        snprintf(v0, sizeof(v0), "%d", alerts);
        snprintf(v1, sizeof(v1), "%u", (unsigned)(rf ? rf->ble_total : 0));
        snprintf(v2, sizeof(v2), "%s", (rf && rf->deauth_pps > 0) ? "ALERT" : "ARMED");
        c0 = (alerts > 0) ? OB_CRIMSON : OB_EMERALD;
        c2 = (rf && rf->deauth_pps > 0) ? OB_CRIMSON : OB_CYAN;
    } else if (s_pil == PIL_RED) {
        spr = &spr_icon_red;
        sub = "RECON // AUDIT // PROBES";
        cta = "[ OPEN RED TEAM ]";
        snprintf(v0, sizeof(v0), "%u", (unsigned)(rf ? (rf->ap_2g + rf->ap_5g) : 0));
        snprintf(v1, sizeof(v1), "%u", (unsigned)(rf ? rf->ap_open : 0));
        snprintf(v2, sizeof(v2), "%u", (unsigned)(rf ? rf->probe_count : 0));
        snprintf(l0, sizeof(l0), "APs"); snprintf(l1, sizeof(l1), "OPEN"); snprintf(l2, sizeof(l2), "PROBES");
        c0 = OB_TEXT; c1 = OB_AMBER; c2 = OB_CRIMSON;
    } else if (s_pil == PIL_AUDIO) {
        spr = &spr_icon_music;
        sub = "BPM // KEY // LIVE BOOTH";
        cta = "[ OPEN DJ DECK ]";
        if (fq && fq->bpm_x10 >= 200) snprintf(v0, sizeof(v0), "%u.%u", fq->bpm_x10 / 10, fq->bpm_x10 % 10);
        else snprintf(v0, sizeof(v0), "--.-");
        snprintf(v1, sizeof(v1), "%s", fq ? freq_camelot_code(fq->camelot_idx) : "--");
        snprintf(v2, sizeof(v2), "%u%%", (unsigned)(fq ? fq->spl : 0));
        snprintf(l0, sizeof(l0), "BPM"); snprintf(l1, sizeof(l1), "KEY"); snprintf(l2, sizeof(l2), "BOOTH");
        c0 = OB_GOLD; c1 = OB_VIOLET; c2 = (fq && fq->spl > 85) ? OB_CRIMSON : OB_EMERALD;
    } else if (s_pil == PIL_LORA) {
        spr = &spr_icon_lora;
        sub = "MESHTASTIC // MESHCORE";
        cta = "[ OPEN LORA MESH ]";
        snprintf(v0, sizeof(v0), "%s", lr ? lora_mesh_mode_name(lr->mode) : "OFF");
        snprintf(v1, sizeof(v1), "%u", (unsigned)(lr ? (lr->freq_khz / 1000) : 915));
        snprintf(v2, sizeof(v2), "%u", (unsigned)(lr ? lr->node_count : 0));
        snprintf(l0, sizeof(l0), "MODE"); snprintf(l1, sizeof(l1), "MHZ"); snprintf(l2, sizeof(l2), "NODES");
        c0 = OB_EMERALD; c1 = OB_TEXT; c2 = OB_GOLD;
    } else {
        /* BIG 64x64 faceted DJ-Anubis brand logo on System card! */
        spr = &spr_icon_anubis_lg;
        sub = "WEB DECK // DISPLAY // SD";
        cta = "[ OPEN SYSTEM ]";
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
    gfx_fill_rect(cx + 12, cy + ch - 38, cw - 24, 28, acc);
    gfx_rect(cx + 10, cy + ch - 40, cw - 20, 32, OB_CRIMSON);
    gfx_rtext_center(SCREEN_W / 2, cy + ch - 31, cta, OB_BG, RFONT_MD);

    draw_page_dots(PIL_COUNT, s_pil, acc);
}

/* =========================================================================
 * LEVEL 2: TOOL CAROUSEL (Inside Selected Pillar)
 * ========================================================================= */
static void get_tool_meta(int pil, int tool, const char **name, const char **desc)
{
    static const char *b_n[] = { "SURVEILLANCE", "WI-FI IDS", "DRONE // RF", "TRIPWIRE" };
    static const char *b_d[] = {
        "AirTag, Flock LPR, Axon & Meta Glasses",
        "Deauth flood & Evil Twin attack watch",
        "FAA Remote ID drones & RF watch",
        "Wi-Fi CSI room motion tripwire sensor"
    };
    static const char *r_n[] = { "WI-FI RECON", "PROBE OSINT", "LAB BEACON" };
    static const char *r_d[] = {
        "Live AP scanner + security grading",
        "Client probe requests & saved SSIDs",
        "Authorized OBSIDIA-LAB IDS test beacon"
    };
    static const char *a_n[] = { "BPM // KEY", "SPECTRUM", "SETLIST" };
    static const char *a_d[] = {
        "Live mic BPM, Camelot key & mix wheel",
        "Real-time frequency bars & booth SPL",
        "Bookmark tracks to SD & beat mesh"
    };
    static const char *l_n[] = { "MESH CHAT", "NODES // RF" };
    static const char *l_d[] = {
        "Dual Meshtastic + MeshCore live feed",
        "Nearby LoRa nodes, RSSI & 915MHz floor"
    };
    if (pil == PIL_BLUE)  { *name = b_n[tool % 4]; *desc = b_d[tool % 4]; return; }
    if (pil == PIL_RED)   { *name = r_n[tool % 3]; *desc = r_d[tool % 3]; return; }
    if (pil == PIL_AUDIO) { *name = a_n[tool % 3]; *desc = a_d[tool % 3]; return; }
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
    gfx_fill_rect(cx + 18, cy, cw - 36, 3, acc);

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
    gfx_fill_rect(cx + 14, cy + ch - 40, cw - 28, 28, acc);
    gfx_rect(cx + 12, cy + ch - 42, cw - 24, 32, OB_CRIMSON);
    gfx_rtext_center(SCREEN_W / 2, cy + ch - 33, "[ EXECUTE MODULE ]", OB_BG, RFONT_MD);

    draw_page_dots(n, s_tool, acc);
}

/* =========================================================================
 * LEVEL 3: ACTIVE FULL-SCREEN HACKER TOOLS
 * ========================================================================= */
static void draw_surveillance(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SURVEILLANCE", true, OB_CYAN);

    int alerts = rf ? (rf->ble_trackers + rf->ble_drones) : 0;
    uint16_t bcol = (alerts > 0) ? OB_CRIMSON : OB_CYAN;
    draw_cyber_box(8, 31, SCREEN_W - 16, 24, OB_SURF2, bcol, bcol, 6);
    gfx_fill_rect(16, 38, 8, 10, bcol);
    char banner[48];
    snprintf(banner, sizeof(banner), "WATCHLIST: %d  //  BLE LIVE: %u",
             alerts, (unsigned)(rf ? rf->ble_total : 0));
    gfx_rtext(30, 37, banner, OB_TEXT, RFONT_SM);

    int y = 60;
    int shown = 0;
    if (rf) {
        for (int i = 0; i < RF_MAX_BLE && shown < 4; i++) {
            if (rf->ble[i].seen == 0) continue;
            const rf_ble_t *b = &rf->ble[i];
            uint16_t col = OB_CYAN;
            const char *tag = "BLE";
            if (b->kind == BLE_AIRTAG)           { col = OB_CRIMSON; tag = b->is_shadow ? "SHADOW" : "AIRTAG"; }
            else if (b->kind == BLE_FLOCK)       { col = OB_AMBER;   tag = "FLOCK LPR"; }
            else if (b->kind == BLE_AXON)        { col = OB_CYAN;    tag = "AXON CAM"; }
            else if (b->kind == BLE_META_GLASSES){ col = OB_VIOLET;  tag = "META RB"; }
            else if (b->kind == BLE_DRONE_RID)   { col = OB_EMERALD; tag = "DRONE RID"; }
            else if (b->kind == BLE_FLIPPER)     { col = OB_VIOLET;  tag = "FLIPPER"; }
            else if (b->kind == BLE_SMARTTAG || b->kind == BLE_TILE || b->kind == BLE_FMDN) {
                col = OB_AMBER; tag = "TRACKER";
            }

            draw_cyber_box(8, y, SCREEN_W - 16, 40, OB_SURF, OB_BDR_DIM, col, 6);
            gfx_fill_rect(8, y + 4, 3, 32, col);
            gfx_rtext(18, y + 4, b->label[0] ? b->label : "BLE TARGET", OB_TEXT, RFONT_MD);
            char mstr[32];
            snprintf(mstr, sizeof(mstr), "[%s] %02X:%02X:%02X", tag, b->mac[3], b->mac[4], b->mac[5]);
            gfx_rtext(18, y + 23, mstr, col, RFONT_SM);

            char rbuf[16];
            snprintf(rbuf, sizeof(rbuf), "%d dBm", (int)b->rssi);
            gfx_rtext_right(SCREEN_W - 16, y + 5, rbuf, col, RFONT_SM);
            int pct = (b->rssi + 100) * 100 / 60;
            if (pct < 12) pct = 12;
            if (pct > 100) pct = 100;
            draw_led_bar(SCREEN_W - 106, y + 23, 90, 9, pct, col);
            y += 44;
            shown++;
        }
    }
    if (shown == 0) {
        draw_cyber_box(16, 94, SCREEN_W - 32, 76, OB_SURF, OB_BDR, OB_CYAN, 10);
        gfx_rtext_center(SCREEN_W / 2, 112, "SCANNING BLE SPECTRUM...", OB_CYAN, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 136, "AIRTAG // FLOCK // AXON // META // TILE", OB_MUTED, RFONT_SM);
    }
}

static void draw_wifi_ids(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "WI-FI IDS", true, OB_CYAN);
    bool alert = rf && (rf->deauth_pps > 0 || rf->twin_anom > 0);
    uint16_t col = alert ? OB_CRIMSON : OB_EMERALD;
    draw_cyber_box(8, 32, SCREEN_W - 16, 46, OB_SURF2, col, col, 8);
    gfx_rtext(18, 38, alert ? "!! ATTACK DETECTED !!" : "AIRSPACE NOMINAL", col, RFONT_MD);
    char sub[56];
    snprintf(sub, sizeof(sub), "DEAUTH: %u/s (%lu)  //  TWINS: %u",
             (unsigned)(rf ? rf->deauth_pps : 0),
             (unsigned long)(rf ? rf->deauth_total : 0),
             (unsigned)(rf ? rf->twin_anom : 0));
    gfx_rtext(18, 58, sub, OB_MUTED, RFONT_SM);

    draw_cyber_box(8, 86, SCREEN_W - 16, 146, OB_SURF, OB_BDR, OB_CYAN, 10);
    gfx_rtext(18, 94, "2.4GHZ SPECTRUM // CH 01-13", OB_CYAN, RFONT_SM);
    for (int i = 0; i < RF_SPEC_2G_BINS; i++) {
        int val = rf ? rf->spec_2g[i] : 0;
        int bh = (val * 96) / 100;
        if (bh < 5) bh = 5;
        int bx = 20 + i * 22;
        uint16_t bc = (val > 70) ? OB_CRIMSON : (val > 40) ? OB_GOLD : OB_CYAN;
        gfx_fill_rect(bx, 214 - bh, 14, bh, bc);
        gfx_hline(bx, 214 - bh, 14, OB_TEXT);
    }
}

static void draw_csi_tripwire(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "CSI TRIPWIRE", true, OB_CYAN);
    bool armed = rf && rf->csi_armed;
    bool breach = rf && rf->csi_breach;
    uint16_t col = breach ? OB_CRIMSON : armed ? OB_EMERALD : OB_GOLD;

    draw_cyber_box(8, 32, SCREEN_W - 16, 38, OB_SURF2, col, col, 8);
    gfx_rtext(18, 43, breach ? "!! MOTION BREACH !!" : armed ? "TRIPWIRE ARMED" : "STANDBY", col, RFONT_MD);
    gfx_fill_rect(SCREEN_W - 90, 38, 74, 26, col);
    gfx_rtext_center(SCREEN_W - 53, 45, armed ? "DISARM" : "ARM", OB_BG, RFONT_SM);

    draw_cyber_box(8, 78, SCREEN_W - 16, 152, OB_SURF, OB_BDR, col, 10);
    gfx_rtext(18, 88, "LIVE WI-FI CSI OSCILLOSCOPE", OB_MUTED, RFONT_SM);
    if (rf) {
        for (int i = 1; i < RF_CSI_WAVE_LEN; i++) {
            int x0 = 18 + ((i - 1) * (SCREEN_W - 36)) / RF_CSI_WAVE_LEN;
            int x1 = 18 + (i * (SCREEN_W - 36)) / RF_CSI_WAVE_LEN;
            int y0 = 216 - (rf->csi_wave[i - 1] * 98) / 100;
            int y1 = 216 - (rf->csi_wave[i] * 98) / 100;
            gfx_thick_line(x0, y0, x1, y1, col);
        }
    }
}

static void draw_wifi_recon(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "WI-FI RECON", true, OB_CRIMSON);
    int y = 32;
    int shown = 0;
    if (rf) {
        for (int i = 0; i < RF_MAX_APS && shown < 5; i++) {
            if (!rf->aps[i].ssid[0]) continue;
            const rf_ap_t *a = &rf->aps[i];
            const char *g = (a->auth_lvl == 0) ? "OPEN" : (a->auth_lvl == 1) ? "WEP" : (a->auth_lvl == 3) ? "WPA3" : "WPA2";
            uint16_t gc = (a->auth_lvl <= 1) ? OB_CRIMSON : (a->auth_lvl == 3) ? OB_EMERALD : OB_GOLD;
            draw_cyber_box(8, y, SCREEN_W - 16, 37, OB_SURF, OB_BDR_DIM, gc, 5);
            gfx_fill_rect(8, y + 4, 3, 29, gc);
            char ss[22];
            snprintf(ss, sizeof(ss), "%.20s", a->ssid);
            gfx_rtext(18, y + 4, ss, OB_TEXT, RFONT_MD);
            char meta[36];
            snprintf(meta, sizeof(meta), "CH%02u // %02X:%02X:%02X // %ddBm",
                     (unsigned)a->channel, a->bssid[3], a->bssid[4], a->bssid[5], (int)a->rssi);
            gfx_rtext(18, y + 21, meta, OB_MUTED, RFONT_SM);
            draw_cyber_box(SCREEN_W - 64, y + 8, 48, 20, OB_INSET, gc, gc, 4);
            gfx_rtext_center(SCREEN_W - 40, y + 12, g, gc, RFONT_SM);
            y += 41;
            shown++;
        }
    }
    if (shown == 0) {
        gfx_rtext_center(SCREEN_W / 2, 120, "SWEEPING WI-FI CHANNELS...", OB_CRIMSON, RFONT_MD);
    }
}

static void draw_probe_osint(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "PROBE OSINT", true, OB_CRIMSON);
    int y = 34;
    int cnt = rf ? rf->probe_count : 0;
    if (cnt > 5) cnt = 5;
    for (int i = 0; i < cnt; i++) {
        draw_cyber_box(8, y, SCREEN_W - 16, 37, OB_SURF, OB_BDR_DIM, OB_CRIMSON, 5);
        gfx_fill_rect(8, y + 4, 3, 29, OB_CRIMSON);
        char ss[26];
        snprintf(ss, sizeof(ss), "%.24s", rf->probes[i].ssid);
        gfx_rtext(18, y + 4, ss, OB_TEXT, RFONT_MD);
        char mb[36];
        snprintf(mb, sizeof(mb), "SRC %02X:%02X:%02X // %d dBm",
                 rf->probes[i].src_mac[3], rf->probes[i].src_mac[4], rf->probes[i].src_mac[5],
                 (int)rf->probes[i].rssi);
        gfx_rtext(18, y + 21, mb, OB_AMBER, RFONT_SM);
        y += 41;
    }
    if (cnt == 0) {
        draw_cyber_box(16, 94, SCREEN_W - 32, 74, OB_SURF, OB_BDR, OB_CRIMSON, 10);
        gfx_rtext_center(SCREEN_W / 2, 112, "SNIFFING PROBE REQUESTS...", OB_CRIMSON, RFONT_MD);
        gfx_rtext_center(SCREEN_W / 2, 136, "CAPTURING SAVED CLIENT SSIDS", OB_MUTED, RFONT_SM);
    }
}

static void draw_lab_beacon(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "LAB BEACON", true, OB_CRIMSON);
    bool on = rf && rf->beacon_lab_active;
    uint16_t col = on ? OB_CRIMSON : OB_GOLD;
    draw_cyber_box(14, 42, SCREEN_W - 28, 128, OB_SURF, col, col, 12);
    gfx_rtext_center(SCREEN_W / 2, 58, "AUTHORIZED IDS TEST LAB", OB_TEXT, RFONT_MD);
    gfx_rtext_center(SCREEN_W / 2, 84, "BROADCASTS BENIGN OBSIDIA-LAB BEACON", OB_MUTED, RFONT_SM);
    gfx_rtext_center(SCREEN_W / 2, 102, "TO VERIFY BLUE TEAM ALERT PIPELINES", OB_MUTED, RFONT_SM);
    char tx[36];
    snprintf(tx, sizeof(tx), "STATE: %s  //  TX: %lu", on ? "ACTIVE" : "OFF", (unsigned long)(rf ? rf->beacon_lab_tx : 0));
    gfx_rtext_center(SCREEN_W / 2, 130, tx, col, RFONT_MD);

    gfx_fill_rect(36, 184, SCREEN_W - 72, 34, on ? OB_CRIMSON : OB_GOLD);
    gfx_rtext_center(SCREEN_W / 2, 193, on ? "[ STOP LAB BEACON ]" : "[ ARM LAB BEACON ]", OB_BG, RFONT_MD);
}

static void draw_dj_deck(const rf_state_t *rf, const freq_state_t *fq, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "DJ // DECK", true, OB_VIOLET);
    bool hit = fq && fq->beat_hit;
    draw_cyber_box(8, 34, 148, 108, OB_SURF, hit ? OB_GOLD : OB_BDR, hit ? OB_GOLD : OB_CRIMSON, 10);
    gfx_rtext(18, 44, "LIVE BPM", OB_MUTED, RFONT_SM);
    char bstr[16];
    if (fq && fq->bpm_x10 >= 200) snprintf(bstr, sizeof(bstr), "%u.%u", fq->bpm_x10 / 10, fq->bpm_x10 % 10);
    else snprintf(bstr, sizeof(bstr), "--.-");
    gfx_rtext(18, 66, bstr, hit ? OB_GOLD : OB_TEXT, RFONT_LG);
    gfx_rtext(18, 112, "TAP / CLICK = TEMPO", OB_CRIMSON, RFONT_SM);

    draw_cyber_box(164, 34, 148, 108, OB_SURF, OB_VIOLET, OB_VIOLET, 10);
    gfx_rtext(174, 44, "CAMELOT KEY", OB_MUTED, RFONT_SM);
    char kstr[20];
    if (fq) snprintf(kstr, sizeof(kstr), "%s %s", freq_camelot_code(fq->camelot_idx), freq_key_name(fq->camelot_idx));
    else snprintf(kstr, sizeof(kstr), "--");
    gfx_rtext(174, 66, kstr, OB_VIOLET, RFONT_LG);
    uint8_t m1 = 0, p1 = 0, rel = 0;
    if (fq) freq_harmonic_neighbors(fq->camelot_idx, &m1, &p1, &rel);
    char mix[32];
    snprintf(mix, sizeof(mix), "MIX: %s / %s / %s",
             freq_camelot_code(m1), freq_camelot_code(p1), freq_camelot_code(rel));
    gfx_rtext(174, 112, mix, OB_GOLD, RFONT_SM);

    draw_cyber_box(8, 150, SCREEN_W - 16, 80, OB_SURF, OB_BDR, OB_VIOLET, 8);
    for (int i = 0; i < 12; i++) {
        int val = fq ? fq->chroma[i] : 0;
        int bh = (val * 54) / 100;
        if (bh < 5) bh = 5;
        int bx = 20 + i * 24;
        uint16_t bc = (i % 3 == 0) ? OB_CRIMSON : (i % 3 == 1) ? OB_VIOLET : OB_GOLD;
        gfx_fill_rect(bx, 218 - bh, 16, bh, bc);
        gfx_hline(bx, 218 - bh, 16, OB_TEXT);
    }
}

static void draw_dj_spectrum(const rf_state_t *rf, const freq_state_t *fq, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SPECTRUM // SPL", true, OB_VIOLET);
    int spl = fq ? (int)fq->spl : 0;
    bool red = spl > 85;
    draw_cyber_box(8, 32, SCREEN_W - 16, 40, OB_SURF2, red ? OB_CRIMSON : OB_VIOLET, red ? OB_CRIMSON : OB_GOLD, 8);
    char sbuf[44];
    snprintf(sbuf, sizeof(sbuf), "BOOTH SPL: %d%%  %s", spl, red ? "// REDLINE!" : "// CLEAN");
    gfx_rtext(18, 44, sbuf, red ? OB_CRIMSON : OB_EMERALD, RFONT_MD);

    draw_cyber_box(8, 80, SCREEN_W - 16, 150, OB_SURF, OB_BDR, OB_VIOLET, 10);
    for (int i = 0; i < FREQ_EQ_BINS; i++) {
        int v = fq ? fq->eq[i] : 0;
        int bh = (v * 120) / 100;
        if (bh < 5) bh = 5;
        int bx = 20 + i * 24;
        uint16_t c = (v > 75) ? OB_CRIMSON : (v > 45) ? OB_GOLD : OB_VIOLET;
        gfx_fill_rect(bx, 218 - bh, 16, bh, c);
        gfx_hline(bx, 218 - bh, 16, OB_TEXT);
    }
}

static void draw_dj_setlist(const rf_state_t *rf, const freq_state_t *fq, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SETLIST // SYNC", true, OB_VIOLET);
    draw_cyber_box(12, 38, SCREEN_W - 24, 126, OB_SURF, OB_VIOLET, OB_CRIMSON, 10);
    gfx_rtext(24, 50, "TRACKID BOOKMARK + BEAT MESH", OB_TEXT, RFONT_MD);
    char b1[44];
    snprintf(b1, sizeof(b1), "LIVE: %u.%u BPM  //  KEY %s",
             fq ? fq->bpm_x10 / 10 : 0, fq ? fq->bpm_x10 % 10 : 0,
             fq ? freq_camelot_code(fq->camelot_idx) : "--");
    gfx_rtext(24, 80, b1, OB_GOLD, RFONT_SM);
    char b2[44];
    snprintf(b2, sizeof(b2), "MESH: %s  //  TAGS: %u",
             (fq && fq->mesh_rx_locked) ? "FOLLOWER SYNC" : "CONDUCTOR",
             (unsigned)(fq ? fq->tag_count : 0));
    gfx_rtext(24, 104, b2, OB_EMERALD, RFONT_SM);
    gfx_rtext(24, 128, "LOG: /sdcard/SCALEWATCH/trackid", OB_MUTED, RFONT_SM);

    gfx_fill_rect(32, 180, SCREEN_W - 64, 34, OB_VIOLET);
    gfx_rect(30, 178, SCREEN_W - 60, 38, OB_CRIMSON);
    gfx_rtext_center(SCREEN_W / 2, 189, "[ BOOKMARK TRACK ]", OB_BG, RFONT_MD);
}

static void draw_lora_chat(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "LORA MESH", true, OB_EMERALD);

    lora_mode_t m = lr ? lr->mode : LORA_MODE_BOTH;
    const char *lbls[3] = { "BOTH", "MESHTASTIC", "MESHCORE" };
    uint16_t cols[3] = { OB_EMERALD, OB_CYAN, OB_GOLD };
    int xs[3] = { 8, 60, 152 };
    int ws[3] = { 48, 88, 80 };
    for (int i = 0; i < 3; i++) {
        bool on = ((int)m == i);
        draw_cyber_box(xs[i], 32, ws[i], 22,
                       on ? gfx_blend(OB_BG, cols[i], 70) : OB_SURF,
                       on ? cols[i] : OB_BDR_DIM, cols[i], on ? 5 : 0);
        gfx_rtext_center(xs[i] + ws[i] / 2, 37, lbls[i], on ? OB_TEXT : OB_MUTED, RFONT_SM);
    }
    gfx_rtext_right(SCREEN_W - 10, 37, "US 915", OB_EMERALD, RFONT_SM);

    int y = 60;
    int shown = 0;
    if (lr && lr->msg_count > 0) {
        for (int i = 0; i < lr->msg_count && shown < 3; i++) {
            const lora_msg_t *msg = &lr->msgs[i];
            bool is_mt = (msg->net == LORA_NET_MESHTASTIC);
            uint16_t nc = is_mt ? OB_CYAN : OB_GOLD;
            draw_cyber_box(8, y, SCREEN_W - 16, 43, OB_SURF, OB_BDR_DIM, nc, 5);
            gfx_fill_rect(14, y + 6, 24, 15, nc);
            gfx_rtext_center(26, y + 8, is_mt ? "MT" : "MC", OB_BG, RFONT_SM);
            gfx_rtext(44, y + 5, msg->sender, OB_TEXT, RFONT_MD);
            char rb[16];
            snprintf(rb, sizeof(rb), "%d dBm", (int)msg->rssi);
            gfx_rtext_right(SCREEN_W - 16, y + 7, rb, nc, RFONT_SM);
            char tb[38];
            snprintf(tb, sizeof(tb), "%.36s", msg->text);
            gfx_rtext(14, y + 25, tb, OB_MUTED, RFONT_SM);
            y += 47;
            shown++;
        }
    } else {
        draw_cyber_box(12, 70, SCREEN_W - 24, 96, OB_SURF, OB_BDR, OB_EMERALD, 10);
        gfx_rtext_center(SCREEN_W / 2, 90,
                         (lr && lr->hw_present) ? "SX1262 RX ACTIVE // 915 MHZ" : "SX1262 NOT DETECTED",
                         (lr && lr->hw_present) ? OB_EMERALD : OB_CRIMSON, RFONT_MD);
        char st[52];
        snprintf(st, sizeof(st), "%s // NOISE %d dBm",
                 (lr && lr->active_rx_net == LORA_NET_MESHTASTIC) ? "MESHTASTIC 906.875" : "MESHCORE 910.525",
                 (int)(lr ? lr->noise_dbm : -112));
        gfx_rtext_center(SCREEN_W / 2, 116, st, OB_MUTED, RFONT_SM);
        gfx_rtext_center(SCREEN_W / 2, 138, "TYPE ON KEYBOARD + ENTER TO TX", OB_GOLD, RFONT_SM);
    }

    draw_cyber_box(8, SCREEN_H - 32, SCREEN_W - 16, 26, OB_SURF2, OB_EMERALD, OB_CRIMSON, 5);
    if (s_chat_len > 0) {
        gfx_rtext(16, SCREEN_H - 25, s_chat_buf, OB_TEXT, RFONT_SM);
    } else {
        gfx_rtext(16, SCREEN_H - 25, "> TYPE MESSAGE + ENTER...", OB_MUTED, RFONT_SM);
    }
    gfx_fill_rect(SCREEN_W - 54, SCREEN_H - 29, 42, 20, OB_EMERALD);
    gfx_rtext_center(SCREEN_W - 33, SCREEN_H - 25, "TX", OB_BG, RFONT_SM);
}

static void draw_lora_nodes(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "LORA NODES", true, OB_EMERALD);
    char hdr[56];
    snprintf(hdr, sizeof(hdr), "MT:%lu  //  MC:%lu  //  FLOOR:%d dBm",
             (unsigned long)(lr ? lr->rx_mt_count : 0),
             (unsigned long)(lr ? lr->rx_mc_count : 0),
             (int)(lr ? lr->noise_dbm : -112));
    draw_cyber_box(8, 32, SCREEN_W - 16, 24, OB_SURF2, OB_EMERALD, OB_EMERALD, 5);
    gfx_rtext_center(SCREEN_W / 2, 38, hdr, OB_EMERALD, RFONT_SM);

    int y = 62;
    int cnt = lr ? lr->node_count : 0;
    if (cnt > 4) cnt = 4;
    for (int i = 0; i < cnt; i++) {
        const lora_node_t *nd = &lr->nodes[i];
        uint16_t nc = (nd->net == LORA_NET_MESHTASTIC) ? OB_CYAN : OB_GOLD;
        draw_cyber_box(8, y, SCREEN_W - 16, 38, OB_SURF, OB_BDR_DIM, nc, 5);
        gfx_fill_rect(14, y + 10, 24, 18, nc);
        gfx_rtext_center(26, y + 13, (nd->net == LORA_NET_MESHTASTIC) ? "MT" : "MC", OB_BG, RFONT_SM);
        gfx_rtext(46, y + 11, nd->name, OB_TEXT, RFONT_MD);
        char s[24];
        snprintf(s, sizeof(s), "%ddBm SNR%+d", (int)nd->rssi, (int)nd->snr);
        gfx_rtext_right(SCREEN_W - 16, y + 12, s, nc, RFONT_SM);
        y += 42;
    }
    if (cnt == 0) {
        gfx_rtext_center(SCREEN_W / 2, 130, "NO LORA NODES HEARD YET", OB_MUTED, RFONT_MD);
    }
}

/* =========================================================================
 * SYSTEM MENU — BIG 64x64 FACETED DJ-ANUBIS BRAND LOGO + HACKER CONTROLS
 * ========================================================================= */
static void draw_system(const rf_state_t *rf, const lora_state_t *lr)
{
    draw_top_bar(rf, lr, "SYSTEM", true, OB_CRIMSON);

    /* Prominent Brand Header with BIG 64x64 Faceted DJ-Anubis Logo */
    draw_cyber_box(8, 32, SCREEN_W - 16, 76, OB_SURF, OB_CRIMSON, OB_RED_GLOW, 10);
    draw_cyber_box(14, 38, 64, 64, OB_INSET, OB_BDR, OB_CRIMSON, 6);
    gfx_blit_a4(14, 38, spr_icon_anubis_lg.w, spr_icon_anubis_lg.h,
                spr_icon_anubis_lg.rgb565, spr_icon_anubis_lg.alpha4);
    gfx_rtext(89, 43, "OBSIDIA", OB_CRIMSON, RFONT_LG);
    gfx_rtext(88, 42, "OBSIDIA", OB_TEXT, RFONT_LG);
    char bver[40];
    snprintf(bver, sizeof(bver), "v2.2 // %s", BOARD_NAME);
    gfx_rtext(88, 69, bver, OB_GOLD, RFONT_SM);
    char up[36];
    snprintf(up, sizeof(up), "SD:%s // LORA:%s",
             (rf && rf->sd_mounted) ? "OK" : "NONE",
             (lr && lr->hw_present) ? "SX1262" : "OFF");
    gfx_rtext(88, 86, up, OB_MUTED, RFONT_SM);

    /* 3 Crisp Interactive Red & Black Control Rows */
    bool ap = rf && rf->ap_running;
    draw_cyber_box(8, 114, SCREEN_W - 16, 36, OB_SURF2, ap ? OB_EMERALD : OB_BDR, ap ? OB_EMERALD : OB_CRIMSON, 6);
    gfx_rtext(18, 120, "WEB DECK AP (192.168.4.1)", OB_TEXT, RFONT_MD);
    gfx_rtext(18, 136, ap ? "SSID: OBSIDIA // ACTIVE" : "TAP TO START OPEN AP", OB_MUTED, RFONT_SM);
    gfx_fill_rect(SCREEN_W - 62, 121, 46, 22, ap ? OB_EMERALD : OB_CRIMSON);
    gfx_rtext_center(SCREEN_W - 39, 126, ap ? "ON" : "OFF", OB_BG, RFONT_SM);

    draw_cyber_box(8, 155, SCREEN_W - 16, 36, OB_SURF2, OB_BDR, OB_GOLD, 6);
    gfx_rtext(18, 161, "DISPLAY BRIGHTNESS", OB_TEXT, RFONT_MD);
    char br[40];
    snprintf(br, sizeof(br), "LEVEL: %u%%  (TAP TO CYCLE)", (unsigned)g_cfg.brightness);
    gfx_rtext(18, 177, br, OB_GOLD, RFONT_SM);

    draw_cyber_box(8, 196, SCREEN_W - 16, 36, OB_SURF2, OB_BDR, OB_CYAN, 6);
    gfx_rtext(18, 202, "RF DEMO SIMULATOR", OB_TEXT, RFONT_MD);
    gfx_rtext(18, 218, rf ? rf_scales_sim_name(rf->sim_mode) : "LIVE RF", OB_CYAN, RFONT_SM);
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

static void render_cb(void *arg)
{
    render_ctx_t *c = (render_ctx_t *)arg;
    gfx_clear(OB_BG);

    /* Live falling Egyptian Hieroglyph Matrix Rain in the pitch-black background */
    draw_hieroglyph_rain(c->now_ms, pillar_accent(s_pil), (s_lvl == LVL_ACTIVE_TOOL));

    if (s_lvl == LVL_HOME) {
        draw_home_carousel(c->rf, c->fq, c->lr);
    } else if (s_lvl == LVL_TOOL_CAROUSEL) {
        draw_tool_carousel(c->rf, c->lr);
    } else {
        if (s_pil == PIL_BLUE) {
            if (s_tool == 0) draw_surveillance(c->rf, c->lr);
            else if (s_tool == 1) draw_wifi_ids(c->rf, c->lr);
            else if (s_tool == 2) draw_surveillance(c->rf, c->lr);
            else draw_csi_tripwire(c->rf, c->lr);
        } else if (s_pil == PIL_RED) {
            if (s_tool == 0) draw_wifi_recon(c->rf, c->lr);
            else if (s_tool == 1) draw_probe_osint(c->rf, c->lr);
            else draw_lab_beacon(c->rf, c->lr);
        } else if (s_pil == PIL_AUDIO) {
            if (s_tool == 0) draw_dj_deck(c->rf, c->fq, c->lr);
            else if (s_tool == 1) draw_dj_spectrum(c->rf, c->fq, c->lr);
            else draw_dj_setlist(c->rf, c->fq, c->lr);
        } else if (s_pil == PIL_LORA) {
            if (s_tool == 0) draw_lora_chat(c->rf, c->lr);
            else draw_lora_nodes(c->rf, c->lr);
        } else {
            draw_system(c->rf, c->lr);
        }
    }

    if (c->now_ms < s_toast_until && s_toast[0]) {
        draw_cyber_box(50, SCREEN_H - 36, SCREEN_W - 100, 26, OB_SURF2, OB_CRIMSON, OB_GOLD, 6);
        gfx_rtext_center(SCREEN_W / 2, SCREEN_H - 29, s_toast, OB_GOLD, RFONT_SM);
    }
}

void obsidia_ui_init(void)
{
    s_lvl = LVL_HOME;
    s_pil = PIL_BLUE;
    s_tool = 0;
    s_chat_len = 0;
    s_chat_buf[0] = '\0';
}

static void boot_cb(void *arg)
{
    int step = *(int *)arg;
    gfx_clear(OB_BG);

    /* Subtle crimson Hieroglyph Matrix Rain cascading behind the DJ-Anubis splash */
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
    gfx_fill_rect(SCREEN_W / 2 - 90, 222, 180, 6, OB_SURF2);
    if (pw > 4) {
        gfx_fill_rect(SCREEN_W / 2 - 90, 222, pw, 6,
                      gfx_lerp_col(OB_CRIMSON, OB_GOLD, (uint8_t)(pw * 255 / 180)));
    }
}

void obsidia_ui_play_boot(void)
{
    for (int i = 1; i <= 22; i++) {
        gfx_render_frame(boot_cb, &i);
        vTaskDelay(pdMS_TO_TICKS(55));
    }
    vTaskDelay(pdMS_TO_TICKS(650));
}

static void trigger_open(uint32_t now_ms)
{
    if (s_lvl == LVL_HOME) {
        s_tool = 0;
        s_lvl = (s_pil == PIL_SYSTEM) ? LVL_ACTIVE_TOOL : LVL_TOOL_CAROUSEL;
    } else if (s_lvl == LVL_TOOL_CAROUSEL) {
        s_lvl = LVL_ACTIVE_TOOL;
    } else {
        if (s_pil == PIL_BLUE && s_tool == 3) {
            rf_scales_csi_toggle();
            show_toast("TRIPWIRE TOGGLED", now_ms);
        } else if (s_pil == PIL_RED && s_tool == 2) {
            rf_scales_toggle_beacon_lab();
            show_toast("LAB BEACON TOGGLED", now_ms);
        } else if (s_pil == PIL_AUDIO && s_tool == 0) {
            freq_tap_tempo();
        } else if (s_pil == PIL_AUDIO && s_tool == 2) {
            freq_tag_trackid();
            freq_state_t fq;
            freq_engine_get_state(&fq);
            sd_store_log_trackid(&fq);
            show_toast("TRACK BOOKMARKED", now_ms);
        } else if (s_pil == PIL_LORA && s_tool == 0) {
            if (s_chat_len > 0) {
                lora_mesh_send_text(s_chat_buf);
                s_chat_len = 0; s_chat_buf[0] = '\0';
                show_toast("LORA TX SENT", now_ms);
            } else {
                lora_mesh_cycle_mode();
            }
        }
    }
}

static void trigger_back(void)
{
    if (s_lvl == LVL_ACTIVE_TOOL) {
        s_lvl = (s_pil == PIL_SYSTEM) ? LVL_HOME : LVL_TOOL_CAROUSEL;
    } else if (s_lvl == LVL_TOOL_CAROUSEL) {
        s_lvl = LVL_HOME;
    }
}

void obsidia_ui_handle_input(const input_event_t *ev)
{
    if (!ev) return;
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000LL);

    if (ev->type == IN_KEY && s_lvl == LVL_ACTIVE_TOOL && s_pil == PIL_LORA && s_tool == 0) {
        char k = ev->key;
        if (k == '\r' || k == '\n') {
            if (s_chat_len > 0) {
                lora_mesh_send_text(s_chat_buf);
                s_chat_len = 0; s_chat_buf[0] = '\0';
                show_toast("LORA TX SENT", now_ms);
            }
            return;
        }
        if (k == 0x08 || k == 0x7F) {
            if (s_chat_len > 0) s_chat_buf[--s_chat_len] = '\0';
            else trigger_back();
            return;
        }
        if (k >= 0x20 && k <= 0x7E && s_chat_len < (int)sizeof(s_chat_buf) - 1) {
            s_chat_buf[s_chat_len++] = k;
            s_chat_buf[s_chat_len] = '\0';
            return;
        }
    }

    if (ev->type == IN_NEXT || ev->type == IN_SWIPE_LEFT) {
        if (s_lvl == LVL_HOME) s_pil = (s_pil + 1) % PIL_COUNT;
        else if (s_lvl == LVL_TOOL_CAROUSEL) s_tool = (s_tool + 1) % tool_count_for(s_pil);
    } else if (ev->type == IN_PREV || ev->type == IN_SWIPE_RIGHT) {
        if (s_lvl == LVL_HOME) s_pil = (s_pil + PIL_COUNT - 1) % PIL_COUNT;
        else if (s_lvl == LVL_TOOL_CAROUSEL) {
            int n = tool_count_for(s_pil);
            s_tool = (s_tool + n - 1) % n;
        }
    } else if (ev->type == IN_ACTION) {
        trigger_open(now_ms);
    } else if (ev->type == IN_HOME) {
        trigger_back();
    } else if (ev->type == IN_KEY) {
        char k = ev->key;
        if (k == '\r' || k == '\n' || k == ' ') trigger_open(now_ms);
        else if (k == 0x08 || k == 0x1B || k == 'q') trigger_back();
        else if (k == 'd' || k == '.') {
            if (s_lvl == LVL_HOME) s_pil = (s_pil + 1) % PIL_COUNT;
            else if (s_lvl == LVL_TOOL_CAROUSEL) s_tool = (s_tool + 1) % tool_count_for(s_pil);
        } else if (k == 'a' || k == ',') {
            if (s_lvl == LVL_HOME) s_pil = (s_pil + PIL_COUNT - 1) % PIL_COUNT;
            else if (s_lvl == LVL_TOOL_CAROUSEL) {
                int n = tool_count_for(s_pil);
                s_tool = (s_tool + n - 1) % n;
            }
        } else if (k >= '1' && k <= '5') {
            s_pil = k - '1'; s_lvl = LVL_HOME;
        }
    } else if (ev->type == IN_TAP) {
        int x = ev->x, y = ev->y;
        if (s_lvl != LVL_HOME && x < 72 && y < 32) {
            trigger_back();
            return;
        }
        if (s_lvl == LVL_HOME || s_lvl == LVL_TOOL_CAROUSEL) {
            if (x < 34) {
                if (s_lvl == LVL_HOME) s_pil = (s_pil + PIL_COUNT - 1) % PIL_COUNT;
                else { int n = tool_count_for(s_pil); s_tool = (s_tool + n - 1) % n; }
            } else if (x > SCREEN_W - 34) {
                if (s_lvl == LVL_HOME) s_pil = (s_pil + 1) % PIL_COUNT;
                else s_tool = (s_tool + 1) % tool_count_for(s_pil);
            } else if (y >= 34) {
                trigger_open(now_ms);
            }
        } else {
            if (s_pil == PIL_LORA && s_tool == 0) {
                if (y >= 28 && y <= 58) {
                    if (x < 58) lora_mesh_set_mode(LORA_MODE_BOTH);
                    else if (x < 150) lora_mesh_set_mode(LORA_MODE_MESHTASTIC);
                    else if (x < 236) lora_mesh_set_mode(LORA_MODE_MESHCORE);
                    return;
                }
                if (y >= SCREEN_H - 38 && x >= SCREEN_W - 64 && s_chat_len > 0) {
                    lora_mesh_send_text(s_chat_buf);
                    s_chat_len = 0; s_chat_buf[0] = '\0';
                    show_toast("LORA TX SENT", now_ms);
                    return;
                }
            } else if (s_pil == PIL_SYSTEM) {
                if (y >= 114 && y <= 150) {
                    rf_state_t r; rf_scales_get_state(&r);
                    rf_scales_set_ap(!r.ap_running);
                    show_toast(r.ap_running ? "WEB AP OFF" : "WEB AP ON", now_ms);
                } else if (y >= 155 && y <= 191) {
                    g_cfg.brightness = (g_cfg.brightness >= 95) ? 40 : (g_cfg.brightness >= 65) ? 100 : 70;
                    gfx_apply_config();
                    scales_cfg_save(&g_cfg);
                } else if (y >= 196 && y <= 232) {
                    rf_scales_cycle_sim();
                }
                return;
            }
            trigger_open(now_ms);
        }
    }
}

void obsidia_ui_render(const rf_state_t *rf, const freq_state_t *fq,
                       const lora_state_t *lr, uint32_t now_ms)
{
    render_ctx_t ctx = { rf, fq, lr, now_ms };
    gfx_render_frame(render_cb, &ctx);
}
