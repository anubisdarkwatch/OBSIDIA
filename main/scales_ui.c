#include "scales_ui.h"
#include "anubis_sprites.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"
#include "led_aura.h"
#include "scales_cfg.h"
#include "sd_store.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static scales_screen_t s_scr = SCR_HOME;
static float           s_tilt_anim = 0.0f;
static float           s_tilt_bias = 0.0f; /* Smooth bias when tapping Left/Center/Right pan */
static imu_state_t     s_imu = {0};
static char            s_toast[36] = {0};
static uint32_t        s_toast_until = 0;

/* Interactive Modal Pop-Up State (Instructions & Lab Confirmation) */
typedef enum {
    POPUP_NONE = 0,
    POPUP_HELP,
    POPUP_CONFIRM_LAB,
} popup_mode_t;

static popup_mode_t s_popup = POPUP_NONE;

typedef struct {
    const rf_state_t   *rf;
    const freq_state_t *fq;
    uint32_t            now_ms;
    int                 boot_phase;
    int                 boot_frame;
} render_ctx_t;

void scales_ui_init(void)
{
    s_scr = SCR_HOME;
    s_popup = POPUP_NONE;
    s_tilt_anim = 0.0f;
    s_tilt_bias = 0.0f;
}

void scales_ui_open_help(void) { s_popup = POPUP_HELP; }

static void enter_pillar_by_zone(int8_t zone)
{
    if (zone < 0) {
        s_scr = (BOARD_TIER == TIER_DECK) ? SCR_MENU_MAAT : SCR_MAAT_RADAR;
        scales_ui_toast("MA'AT BLUE TEAM", 700);
    } else if (zone > 0) {
        s_scr = (BOARD_TIER == TIER_DECK) ? SCR_MENU_DUAT : SCR_DUAT_LAB;
        scales_ui_toast("DUAT RED TEAM", 700);
    } else {
        s_scr = (BOARD_TIER == TIER_DECK) ? SCR_MENU_FREQ : SCR_FREQ_SCALES;
        scales_ui_toast("MERET MUSIC SCALES", 700);
    }
}

void scales_ui_update_imu(const imu_state_t *imu)
{
    if (!imu) return;
    s_imu = *imu;
    if (s_imu.active && s_imu.flick_select) {
        if (s_popup != POPUP_NONE) {
            s_popup = POPUP_NONE;
        } else if (s_scr == SCR_HOME) {
            enter_pillar_by_zone(s_imu.zone);
        }
    }
}

void scales_ui_toast(const char *msg, uint32_t dur_ms)
{
    if (!msg) return;
    strncpy(s_toast, msg, sizeof(s_toast) - 1);
    s_toast[sizeof(s_toast) - 1] = '\0';
    s_toast_until = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS) + dur_ms;
}

void scales_ui_set_screen(scales_screen_t scr)
{
    if (scr >= SCR_COUNT) scr = SCR_HOME;
    s_scr = scr;
    s_popup = POPUP_NONE;
}

scales_screen_t scales_ui_get_screen(void) { return s_scr; }

uint8_t scales_ui_active_pillar(void)
{
    if (s_scr == SCR_MENU_MAAT || s_scr == SCR_MAAT_RADAR || s_scr == SCR_MAAT_SPEC) return 1;
    if (s_scr == SCR_MENU_FREQ || s_scr == SCR_FREQ_SCALES || s_scr == SCR_FREQ_TRACKID) return 2;
    if (s_scr == SCR_MENU_DUAT || s_scr == SCR_DUAT_LAB) return 3;
    return 0;
}

static scales_screen_t parent_screen_for(scales_screen_t s)
{
    switch (s) {
        case SCR_MAAT_RADAR:
        case SCR_MAAT_SPEC:    return SCR_MENU_MAAT;
        case SCR_FREQ_SCALES:
        case SCR_FREQ_TRACKID: return SCR_MENU_FREQ;
        case SCR_DUAT_LAB:     return SCR_MENU_DUAT;
        default:               return SCR_HOME;
    }
}

/* =========================================================================
 * SHARED VISUAL WIDGETS (Camelot Wheel, Glowing Piano Strip, Anubis Scales)
 * ========================================================================= */
static void draw_camelot_wheel(int cx, int cy, int r_out, uint8_t active_idx, bool beat_pulse)
{
    int r_mid = (r_out * 64) / 100;
    int r_in  = (r_out * 32) / 100;
    uint8_t m1, p1, rel;
    freq_harmonic_neighbors(active_idx, &m1, &p1, &rel);

    for (int sector = 0; sector < 12; sector++) {
        float d0 = -90.0f + sector * 30.0f + 2.0f;
        float d1 = -90.0f + (sector + 1) * 30.0f - 2.0f;

        uint8_t idx_a = (uint8_t)sector;
        uint16_t ca = COL_CARD_HI;
        if (idx_a == active_idx)             ca = beat_pulse ? COL_GOLD_BRIGHT : COL_CRIMSON_GLOW;
        else if (idx_a == m1 || idx_a == p1) ca = COL_CYAN;
        else if (idx_a == rel)               ca = COL_VIOLET;
        gfx_ring_arc(cx, cy, r_in, r_mid - 2, d0, d1, ca);

        uint8_t idx_b = (uint8_t)(12 + sector);
        uint16_t cb = COL_CARD;
        if (idx_b == active_idx)             cb = beat_pulse ? COL_GOLD_BRIGHT : COL_CRIMSON_GLOW;
        else if (idx_b == m1 || idx_b == p1) cb = COL_CYAN;
        else if (idx_b == rel)               cb = COL_VIOLET;
        gfx_ring_arc(cx, cy, r_mid, r_out, d0, d1, cb);
    }

    gfx_fill_circle(cx, cy, r_in - 2, COL_VOID);
    gfx_circle(cx, cy, r_in - 1, beat_pulse ? COL_GOLD_BRIGHT : COL_GOLD);
    gfx_text_center(cx, cy - 7, freq_camelot_code(active_idx), COL_GOLD_BRIGHT, 1);
    gfx_text_center(cx, cy + 1, freq_key_name(active_idx), COL_BONE, 1);
}

static void draw_piano_scale(int x, int y, int w, int h, uint16_t mask, const uint8_t chroma[12])
{
    static const uint8_t IS_SHARP[12] = {0,1,0,1,0,0,1,0,1,0,1,0};
    int kw = w / 12;
    if (kw < 4) kw = 4;
    for (int n = 0; n < 12; n++) {
        int kx = x + n * kw;
        bool in_scale = (mask & (1U << n)) != 0;
        bool hot = chroma && chroma[n] > 55;
        int kh = IS_SHARP[n] ? (h * 62) / 100 : h;
        uint16_t fill = in_scale
            ? (hot ? COL_GOLD_BRIGHT : (IS_SHARP[n] ? COL_CRIMSON_GLOW : COL_CRIMSON))
            : (IS_SHARP[n] ? COL_VOID : COL_CARD_HI);
        gfx_fill_rect(kx + 1, y, kw - 2, kh, fill);
        gfx_rect(kx, y, kw, kh, in_scale ? COL_GOLD : COL_BORDER);
    }
}

#if BOARD_TIER >= TIER_COMPACT
static void draw_scales_icon(int fx, int fy, int half_len, float tilt_deg,
                             uint16_t left_col, uint16_t mid_col, uint16_t right_col, bool pulse)
{
    float rad = tilt_deg * (float)(M_PI / 180.0);
    float c = cosf(rad), s = sinf(rad);

    /* 1. Sculpted Gemini Egyptian Gold Pillar & Stepped Obsidian Pedestal */
    int pil_x = fx - SCALES_PILLAR_W / 2;
    int pil_y = fy - (SCALES_PILLAR_H * 30) / 100;
    gfx_blit(pil_x, pil_y, SCALES_PILLAR_W, SCALES_PILLAR_H, scales_pillar, true);

    /* Subtle pulsing violet/gold beat aura around the Ankh fulcrum gem */
    if (pulse) {
        gfx_glow_dot(fx, pil_y + (SCALES_PILLAR_H * 14) / 100, 4, COL_GOLD_BRIGHT, mid_col);
    }

    int lx = fx - (int)(c * half_len);
    int ly = fy - (int)(s * half_len);
    int rx = fx + (int)(c * half_len);
    int ry = fy + (int)(s * half_len);

    /* 2. Sculpted 3-Layer Metallic Gold Balance Beam (shadow + Ma'at gold + bright specular ridge) */
    gfx_line(lx, ly + 2, rx, ry + 2, COL_GOLD_DIM);
    gfx_line(lx, ly + 1, rx, ry + 1, COL_GOLD);
    gfx_line(lx, ly,     rx, ry,     COL_GOLD_BRIGHT);
    gfx_line(lx, ly - 1, rx, ry - 1, COL_GOLD);

    /* Carved golden lotus end-caps & center fulcrum ring collar */
    gfx_fill_circle(fx, fy, (BOARD_TIER == TIER_DECK) ? 4 : 3, COL_GOLD);
    gfx_circle(fx, fy, (BOARD_TIER == TIER_DECK) ? 4 : 3, COL_GOLD_BRIGHT);
    gfx_fill_circle(lx, ly, 3, COL_GOLD_BRIGHT);
    gfx_circle(lx, ly, 3, COL_GOLD_DIM);
    gfx_fill_circle(rx, ry, 3, COL_GOLD_BRIGHT);
    gfx_circle(rx, ry, 3, COL_GOLD_DIM);

    /* 3. Hanging Braided Gold Suspension Chains -> Ornate Lotus Bowls */
    int drop   = (BOARD_TIER == TIER_DECK) ? 14 : 8;
    int rim_w  = (SCALES_PAN_MAAT_W * 42) / 100;
    int rim_dy = (SCALES_PAN_MAAT_H * 66) / 100;

    int l_pan_x = lx - SCALES_PAN_MAAT_W / 2;
    int l_pan_y = ly + drop;
    int l_rim_y = l_pan_y + rim_dy;
    gfx_line(lx, ly + 2, lx - rim_w, l_rim_y, COL_GOLD);
    gfx_line(lx, ly + 2, lx + rim_w, l_rim_y, COL_GOLD);
    gfx_line(lx, ly + 3, lx - rim_w + 1, l_rim_y, COL_GOLD_DIM);
    gfx_line(lx, ly + 3, lx + rim_w - 1, l_rim_y, COL_GOLD_DIM);
    /* Glowing Cyan Feather of Ma'at in Carved Golden Bowl */
    gfx_blit(l_pan_x, l_pan_y, SCALES_PAN_MAAT_W, SCALES_PAN_MAAT_H, scales_pan_maat, true);
    if (pulse) gfx_glow_dot(lx, l_pan_y + (SCALES_PAN_MAAT_H * 35) / 100, 2, COL_CYAN_GLOW, left_col);

    int r_pan_x = rx - SCALES_PAN_DUAT_W / 2;
    int r_pan_y = ry + drop;
    int r_rim_y = r_pan_y + rim_dy;
    gfx_line(rx, ry + 2, rx - rim_w, r_rim_y, COL_GOLD);
    gfx_line(rx, ry + 2, rx + rim_w, r_rim_y, COL_GOLD);
    gfx_line(rx, ry + 3, rx - rim_w + 1, r_rim_y, COL_GOLD_DIM);
    gfx_line(rx, ry + 3, rx + rim_w - 1, r_rim_y, COL_GOLD_DIM);
    /* Glowing Crimson Ruby Cyber-Scarab in Carved Golden Bowl */
    gfx_blit(r_pan_x, r_pan_y, SCALES_PAN_DUAT_W, SCALES_PAN_DUAT_H, scales_pan_duat, true);
    if (pulse) gfx_glow_dot(rx, r_pan_y + (SCALES_PAN_DUAT_H * 42) / 100, 2, COL_CRIMSON_GLOW, right_col);
}
#endif

/* =========================================================================
 * CINEMATIC ANIMATED BOOT SEQUENCE (Adapts to 160x80 / 240x135 / 320x240)
 * ========================================================================= */
static void draw_boot_cb(void *arg)
{
    const render_ctx_t *c = (const render_ctx_t *)arg;
    gfx_clear(COL_VOID);

    if (c->boot_phase == 0) {
        float p = (float)c->boot_frame / 29.0f;
        int bw = (int)((SCREEN_W - 6) * p);
        gfx_hline(3, 3, bw, COL_CRIMSON);
        gfx_hline(SCREEN_W - 3 - bw, SCREEN_H - 4, bw, COL_GOLD);

        int cx = (BOARD_TIER == TIER_MICRO) ? 5 : (SCREEN_W / 14);
        int cy = (SCREEN_H - ANUBIS_BOOT_CREST_H) / 2;
        int rev = (int)((float)ANUBIS_BOOT_CREST_H * fminf(1.0f, p * 1.3f));
        int gl = (c->boot_frame < 14 && (c->boot_frame % 4 == 0)) ? 2 : 0;
        gfx_blit_scan(cx, cy, ANUBIS_BOOT_CREST_W, ANUBIS_BOOT_CREST_H, anubis_boot_crest, rev, gl);

        int tx = cx + ANUBIS_BOOT_CREST_W + 8;
        int ty = cy + (BOARD_TIER == TIER_DECK ? 14 : 4);
        uint8_t ts = (BOARD_TIER == TIER_DECK) ? 3 : 2;
        gfx_text(tx, ty, "ANUBIS", COL_CRIMSON_GLOW, ts);
        gfx_hline(tx, ty + ts * 8, (int)((SCREEN_W - tx - 8) * p), COL_GOLD_BRIGHT);
        gfx_text(tx, ty + ts * 8 + 4, "SCALEWATCH", COL_GOLD_BRIGHT, (BOARD_TIER == TIER_DECK) ? 2 : 1);
        gfx_text(tx, ty + ts * 8 + (BOARD_TIER == TIER_DECK ? 22 : 14), BOARD_NAME, COL_CYAN, 1);

        int eq_y = SCREEN_H - 9;
        int bars = (SCREEN_W - tx - 8) / 7;
        if (bars > 18) bars = 18;
        for (int b = 0; b < bars; b++) {
            float w = 0.5f + 0.5f * sinf((float)c->boot_frame * 0.35f + (float)b * 0.55f);
            int bh = 2 + (int)(w * (BOARD_TIER == TIER_MICRO ? 14.0f : 26.0f) * p);
            for (int y = 0; y < bh; y++) {
                uint16_t col = (y > bh - 3) ? COL_GOLD_BRIGHT :
                               (y > bh / 2) ? COL_CRIMSON_GLOW : COL_VIOLET;
                gfx_hline(tx + b * 7, eq_y - y, 5, col);
            }
        }
    } else {
        int bx = (SCREEN_W - ANUBIS_BOOT_BANNER_W) / 2;
        int by = (BOARD_TIER == TIER_MICRO) ? 6 : (SCREEN_H / 5);
        gfx_blit(bx, by, ANUBIS_BOOT_BANNER_W, ANUBIS_BOOT_BANNER_H, anubis_boot_banner, false);

        int py = by + ANUBIS_BOOT_BANNER_H + (BOARD_TIER == TIER_MICRO ? 4 : 18);
        gfx_text_center(SCREEN_W / 6,     py, "MAAT BLUE", COL_CYAN, 1);
        gfx_text_center(SCREEN_W / 2,     py, "MERET DJ",  COL_GOLD_BRIGHT, 1);
        gfx_text_center(SCREEN_W * 5 / 6, py, "DUAT RED",  COL_CRIMSON_GLOW, 1);

        int pw = ((SCREEN_W - 16) * c->boot_frame) / 23;
        gfx_fill_rect(8, SCREEN_H - 10, pw, 3, COL_CRIMSON);
        gfx_fill_rect(8 + (pw > 10 ? pw - 10 : 0), SCREEN_H - 10, 10, 3, COL_GOLD_BRIGHT);
    }
}

void scales_ui_play_boot(void)
{
    render_ctx_t c = {0};
    for (int f = 0; f < 30; f++) {
        gfx_set_backlight((uint8_t)((g_cfg.brightness * (f + 1)) / 30));
        c.boot_phase = 0; c.boot_frame = f;
        gfx_render_frame(draw_boot_cb, &c);
        led_aura_set((uint8_t)(255 * f / 29), (uint8_t)(25 * f / 29), (uint8_t)(40 * f / 29));
        vTaskDelay(pdMS_TO_TICKS(28));
    }
    for (int f = 0; f < 24; f++) {
        c.boot_phase = 1; c.boot_frame = f;
        gfx_render_frame(draw_boot_cb, &c);
        led_aura_set(240, (uint8_t)(160 * (0.5f + 0.5f * sinf(f * 0.3f))), 40);
        vTaskDelay(pdMS_TO_TICKS(28));
    }
    gfx_set_backlight(g_cfg.brightness);
}

/* =========================================================================
 * SHARED HEADER CHROME + [?] HELP BUTTON + BOTTOM TOUCH DOCK (320x240)
 * ========================================================================= */
static void draw_chrome(const render_ctx_t *c, const char *title, uint16_t accent, bool show_dock)
{
    int hh = (BOARD_TIER == TIER_DECK) ? 22 : 12;
    gfx_grad_h(0, 0, SCREEN_W, hh, COL_CARD_HI, COL_BG);
    gfx_hline(0, hh, SCREEN_W, accent);

    bool beat = c->fq->beat_hit;

#if BOARD_TIER == TIER_DECK
    if (s_scr != SCR_HOME) {
        /* Left [< BACK] pill button (x=3..58, y=2..19) */
        gfx_fill_round_rect(3, 2, 54, 17, 3, COL_CARD);
        gfx_round_rect(3, 2, 54, 17, 3, accent);
        const char *back_lbl = (parent_screen_for(s_scr) == SCR_HOME) ? "< HOME" : "< BACK";
        gfx_text_center(30, 7, back_lbl, COL_GOLD_BRIGHT, 1);
        gfx_text_center(158, 7, title, COL_BONE, 1);
    } else {
        gfx_glow_dot(9, hh / 2, 2, beat ? COL_GOLD_BRIGHT : accent, accent);
        gfx_text(18, 7, title, COL_BONE, 1);
        /* [SYS] quick button next to [?] on Home (x=254..290) */
        gfx_fill_round_rect(254, 2, 36, 17, 3, COL_CARD);
        gfx_round_rect(254, 2, 36, 17, 3, COL_BORDER);
        gfx_text_center(272, 7, "SYS", COL_ASH, 1);
    }

    /* Right-side [?] Help Pop-Up Button on EVERY Deck screen (x=294..317, y=2..19) */
    gfx_fill_round_rect(294, 2, 23, 17, 3, s_popup == POPUP_HELP ? COL_GOLD : COL_CARD);
    gfx_round_rect(294, 2, 23, 17, 3, COL_GOLD_BRIGHT);
    gfx_text_center(306, 7, "?", s_popup == POPUP_HELP ? COL_VOID : COL_GOLD_BRIGHT, 1);

    if (show_dock) {
        int dy = SCREEN_H - 26;
        gfx_grad_v(0, dy, SCREEN_W, 26, COL_CARD_HI, COL_VOID);
        gfx_hline(0, dy, SCREEN_W, COL_BORDER);
        const char *tabs[4] = { "SCALES", "MA'AT", "MERET", "DUAT" };
        uint16_t cols[4]    = { COL_GOLD_BRIGHT, COL_CYAN, COL_VIOLET, COL_CRIMSON_GLOW };
        uint8_t act_p       = scales_ui_active_pillar();
        for (int i = 0; i < 4; i++) {
            int tx = i * 80;
            bool act = (i == act_p);
            if (act) {
                gfx_fill_rect(tx + 2, dy + 2, 76, 22, gfx_blend(COL_CARD, cols[i], 68));
                gfx_hline(tx + 6, dy + 1, 68, cols[i]);
            }
            gfx_text_center(tx + 40, dy + 9, tabs[i], act ? COL_WHITE : cols[i], 1);
        }
    }
#elif BOARD_TIER == TIER_COMPACT
    gfx_glow_dot(7, hh / 2, 2, beat ? COL_GOLD_BRIGHT : accent, accent);
    gfx_text(15, 2, title, COL_BONE, 1);
    char pill[20];
    snprintf(pill, sizeof(pill), "%.0f %s", (float)c->fq->bpm_x10 * 0.1f, freq_camelot_code(c->fq->camelot_idx));
    gfx_text_right(SCREEN_W - 4, 2, pill, beat ? COL_GOLD_BRIGHT : COL_VIOLET, 1);
#else
    gfx_glow_dot(6, hh / 2, 2, beat ? COL_GOLD_BRIGHT : accent, accent);
    gfx_text(13, 2, title, COL_BONE, 1);
    int px = SCREEN_W - 6 * 6 - 2;
    for (int i = 0; i < 6; i++) {
        gfx_fill_rect(px + i * 6, 4, 4, 3, (i == (int)s_scr) ? accent : COL_CRIMSON_DEEP);
    }
#endif
}

/* =========================================================================
 * SCREEN 00: INTERACTIVE SCALES OF ANUBIS MENU LAUNCHER
 * ========================================================================= */
static void draw_home(const render_ctx_t *c)
{
    draw_chrome(c, (BOARD_TIER == TIER_MICRO) ? "SCALEWATCH" : "ANUBIS // SCALEWATCH", COL_GOLD, false);
    s_tilt_bias *= 0.90f;
    float target;
    if (s_imu.active) {
        target = s_imu.tilt_deg * 0.72f;
        if (target < -26.0f) target = -26.0f;
        if (target >  26.0f) target =  26.0f;
    } else {
        target = s_tilt_bias + (float)c->rf->scales_tilt * 0.12f + 4.5f * sinf((float)c->now_ms * 0.0024f);
    }
    s_tilt_anim = s_tilt_anim * 0.78f + target * 0.22f;

#if BOARD_TIER == TIER_DECK
    /* 320x240 Interactive Scales Launcher — Tap Left/Center/Right Pan OR Bottom Pillar Cards! */
    gfx_blit(12, 30, ANUBIS_HUD_CREST_W, ANUBIS_HUD_CREST_H, anubis_hud_crest, true);

    /* Hero Ornate Gemini Golden Scales of Anubis (x=92..314, y=26..120) */
    draw_scales_icon(202, 52, 68, s_tilt_anim, COL_CYAN, COL_VIOLET, COL_CRIMSON_GLOW, c->fq->beat_hit);

    /* Three Clean, Finger-Friendly Pillar Selector Buttons (y=124..216, h=92) */
    /* 1. LEFT: MA'AT BLUE TEAM */
    bool sel_l = s_imu.active && (s_imu.zone < 0);
    bool sel_c = s_imu.active && (s_imu.zone == 0);
    bool sel_r = s_imu.active && (s_imu.zone > 0);
    gfx_glass_card(7, 124, 98, 92, sel_l ? COL_GOLD_BRIGHT : COL_CYAN, sel_l || c->rf->threat_score >= 40);
    gfx_text_center(56, 132, "MA'AT", COL_CYAN_GLOW, 2);
    gfx_text_center(56, 152, "BLUE TEAM", COL_BONE, 1);
    gfx_hline(17, 165, 78, COL_CYAN_DIM);
    gfx_text_center(56, 171, "RADAR + CSI", COL_ASH, 1);
    gfx_printf(18, 188, (c->rf->threat_score >= 60) ? COL_CRIMSON_GLOW : COL_GREEN, 1,
               "THREAT: %02u", c->rf->threat_score);
    gfx_text_center(56, 202, sel_l ? "> TILTED <" : "[ ENTER ]", sel_l ? COL_GOLD_BRIGHT : COL_CYAN_GLOW, 1);

    /* 2. CENTER: FREQ MUSICAL SCALES */
    gfx_glass_card(111, 124, 98, 92, sel_c ? COL_GOLD_BRIGHT : COL_VIOLET, sel_c || c->fq->beat_hit);
    gfx_text_center(160, 132, "MERET", COL_GOLD_BRIGHT, 2);
    gfx_text_center(160, 152, "MUSIC & DJ", COL_BONE, 1);
    gfx_hline(121, 165, 78, COL_VIOLET);
    gfx_text_center(160, 171, "KEY + BPM", COL_ASH, 1);
    gfx_printf(122, 188, COL_GOLD_BRIGHT, 1, "%.0fBPM  %s",
               (float)c->fq->bpm_x10 * 0.1f, freq_camelot_code(c->fq->camelot_idx));
    gfx_text_center(160, 202, sel_c ? "> LEVEL <" : "[ ENTER ]", COL_GOLD_BRIGHT, 1);

    /* 3. RIGHT: DUAT RED TEAM */
    gfx_glass_card(215, 124, 98, 92, sel_r ? COL_GOLD_BRIGHT : COL_CRIMSON, sel_r || c->rf->beacon_lab_active);
    gfx_text_center(264, 132, "DUAT", COL_CRIMSON_GLOW, 2);
    gfx_text_center(264, 152, "RED TEAM", COL_BONE, 1);
    gfx_hline(225, 165, 78, COL_CRIMSON_DIM);
    gfx_text_center(264, 171, "RECON + LAB", COL_ASH, 1);
    gfx_printf(226, 188, COL_CRIMSON_GLOW, 1, "OPEN AP:%02u", c->rf->ap_open);
    gfx_text_center(264, 202, sel_r ? "> TILTED <" : "[ ENTER ]", sel_r ? COL_GOLD_BRIGHT : COL_CRIMSON_GLOW, 1);

    /* Bottom Plain-English Prompt Bar */
    gfx_fill_rect(0, 221, SCREEN_W, 19, COL_CARD);
    gfx_hline(0, 221, SCREEN_W, COL_BORDER);
    gfx_text_center(160, 227, "TAP A SCALE PAN TO CHOOSE  |  [?] GUIDE", COL_GOLD_BRIGHT, 1);

#elif BOARD_TIER == TIER_COMPACT
    gfx_blit(4, 16, ANUBIS_HUD_CREST_W, ANUBIS_HUD_CREST_H, anubis_hud_crest, true);
    draw_scales_icon(148, 32, 48, s_tilt_anim, COL_CYAN, COL_VIOLET, COL_CRIMSON_GLOW, c->fq->beat_hit);

    bool sel_l = s_imu.active && (s_imu.zone < 0);
    bool sel_c = s_imu.active && (s_imu.zone == 0);
    bool sel_r = s_imu.active && (s_imu.zone > 0);
    if (s_imu.active) {
        gfx_text_center(146, 67, "TILT + CLICK/NOD", COL_GOLD_BRIGHT, 1);
    }

    gfx_glass_card(4, 78, 74, 52, sel_l ? COL_GOLD_BRIGHT : COL_CYAN, sel_l);
    gfx_text_center(41, 83, sel_l ? ">MAAT<" : "MA'AT", sel_l ? COL_GOLD_BRIGHT : COL_CYAN_GLOW, 1);
    gfx_printf(12, 96, COL_GREEN, 2, "%02u", c->rf->threat_score);
    gfx_printf(10, 117, COL_ASH, 1, "2G:%u B:%u", c->rf->ap_2g, c->rf->ble_total);

    gfx_glass_card(82, 78, 76, 52, sel_c ? COL_GOLD_BRIGHT : COL_VIOLET, sel_c || c->fq->beat_hit);
    gfx_text_center(120, 83, sel_c ? ">MERET<" : "MERET", COL_GOLD_BRIGHT, 1);
    gfx_text_center(120, 95, freq_camelot_code(c->fq->camelot_idx), COL_CRIMSON_GLOW, 2);
    gfx_printf(90, 117, COL_BONE, 1, "%.0f %s", (float)c->fq->bpm_x10 * 0.1f, freq_key_name(c->fq->camelot_idx));

    gfx_glass_card(162, 78, 74, 52, sel_r ? COL_GOLD_BRIGHT : COL_CRIMSON, sel_r);
    gfx_text_center(199, 83, sel_r ? ">DUAT<" : "DUAT", sel_r ? COL_GOLD_BRIGHT : COL_CRIMSON_GLOW, 1);
    gfx_printf(172, 96, COL_GOLD_BRIGHT, 2, "%02u", c->rf->ap_open);
    gfx_printf(168, 117, COL_ASH, 1, "PRB:%u IR", c->rf->probe_count);

#else
    gfx_blit(3, 15, ANUBIS_HUD_CREST_W, ANUBIS_HUD_CREST_H, anubis_hud_crest, true);
    gfx_px(23, 35, c->fq->beat_hit ? COL_GOLD_BRIGHT : COL_CRIMSON_GLOW);

    gfx_glass_card(41, 14, 116, 26, COL_GOLD, c->fq->beat_hit);
    gfx_printf(45, 17, COL_CYAN, 1, "B:%02u", c->rf->threat_score);
    gfx_printf(79, 17, COL_GOLD_BRIGHT, 1, "%s", freq_camelot_code(c->fq->camelot_idx));
    gfx_printf(105, 17, COL_CRIMSON_GLOW, 1, "R:%02u", c->rf->ap_open);
    gfx_printf(45, 29, COL_BONE, 1, "2G:%u 5G:%u %.0f", c->rf->ap_2g, c->rf->ap_5g, (float)c->fq->bpm_x10 * 0.1f);

    for (int i = 0; i < 12; i++) {
        int bh = 2 + (c->fq->eq[i] * 18) / 100;
        uint16_t col = (bh > 15) ? COL_GOLD_BRIGHT : (i < 6 ? COL_CYAN : COL_CRIMSON_GLOW);
        gfx_fill_rect(43 + i * 9, 62 - bh, 7, bh, col);
    }

    gfx_fill_rect(0, 67, SCREEN_W, 13, COL_CRIMSON_DEEP);
    gfx_hline(0, 66, SCREEN_W, COL_CRIMSON);
    gfx_ticker(2, 69, SCREEN_W - 4, c->rf->chyron, (int)(c->now_ms / 45), COL_GOLD_BRIGHT);
#endif
}

/* =========================================================================
 * PILLAR 2x2 SUB-MENUS (MA'AT Blue, FREQ Music, DUAT Red) — Touch Deck
 * ========================================================================= */
#if BOARD_TIER == TIER_DECK
static void draw_tile(int x, int y, int w, int h, uint16_t accent,
                      const char *title, const char *sub1, const char *sub2,
                      const char *badge, bool glow)
{
    gfx_glass_card(x, y, w, h, accent, glow);
    gfx_text(x + 10, y + 10, title, COL_WHITE, 1);
    gfx_hline(x + 10, y + 22, w - 20, accent);
    gfx_text(x + 10, y + 29, sub1, COL_BONE, 1);
    gfx_text(x + 10, y + 41, sub2, COL_ASH, 1);
    if (badge && badge[0]) {
        gfx_fill_round_rect(x + 10, y + h - 22, w - 20, 15, 2, COL_VOID);
        gfx_round_rect(x + 10, y + h - 22, w - 20, 15, 2, accent);
        gfx_text_center(x + w / 2, y + h - 18, badge, COL_GOLD_BRIGHT, 1);
    }
}

static void draw_menu_maat(const render_ctx_t *c)
{
    draw_chrome(c, "MA'AT // BLUE TEAM", COL_CYAN, true);
    char b0[24], b1[24], b2[24], b3[24];
    snprintf(b0, sizeof(b0), "BLE:%u  TAGS:%u", c->rf->ble_total, c->rf->ble_trackers);
    snprintf(b1, sizeof(b1), "CSI:%s %02u%%", c->rf->csi_armed ? "ARM" : "OFF", c->rf->csi_motion);
    snprintf(b2, sizeof(b2), "SIM: %s", rf_scales_sim_name(c->rf->sim_mode));
    snprintf(b3, sizeof(b3), "%s", c->rf->ap_running ? "AP: 192.168.4.1" : "SENTINEL+MESH");

    draw_tile(10,  30, 146, 86, COL_CYAN, "1. ANUBIS EYE RADAR",
              "BLE trackers, Flipper", "and Drone Remote ID", b0, c->rf->ble_trackers > 0);
    draw_tile(164, 30, 146, 86, COL_CYAN, "2. RF SPEC + CSI",
              "Wi-Fi spectrum & CSI", "motion tripwire wave", b1, c->rf->csi_breach);
    draw_tile(10, 122, 146, 86, COL_GOLD, "3. THREAT SIMULATOR",
              "Test Evil-Twin, Deauth", "and Drone alerts live", b2, c->rf->sim_mode != SIM_NONE);
    draw_tile(164, 122, 146, 86, COL_GOLD, "4. SYSTEM & WEB AP",
              "Open AP, LED aura,", "MicroSD & diagnostics", b3, c->rf->ap_running);
}

static void draw_menu_freq(const render_ctx_t *c)
{
    draw_chrome(c, "MERET // MUSIC SCALES", COL_VIOLET, true);
    char b0[24], b1[24], b2[24], b3[24];
    snprintf(b0, sizeof(b0), "KEY: %s (%s) %.0f",
             freq_key_name(c->fq->camelot_idx), freq_camelot_code(c->fq->camelot_idx),
             (float)c->fq->bpm_x10 * 0.1f);
    snprintf(b1, sizeof(b1), "SETLIST: %02u TAGS", c->fq->tag_count);
    snprintf(b2, sizeof(b2), "SRC: %s", freq_source_name(c->fq->source));
    snprintf(b3, sizeof(b3), "OPEN POP-UP GUIDE");

    draw_tile(10,  30, 146, 86, COL_VIOLET, "1. CAMELOT + PIANO",
              "Harmonic wheel, piano", "scale keys & BPM EQ", b0, c->fq->beat_hit);
    draw_tile(164, 30, 146, 86, COL_GOLD, "2. TRACKID & MESH",
              "Tagged track log &", "Beat-Commander sync", b1, c->fq->tag_count > 0);
    draw_tile(10, 122, 146, 86, COL_CYAN, "3. TAP TEMPO NOW",
              "Tap repeatedly here", "to set live BPM clock", b2, false);
    draw_tile(164, 122, 146, 86, COL_CRIMSON_GLOW, "4. AUDIO SETUP GUIDE",
              "How to sync T-Deck,", "StickS3, Mic or PC", b3, false);
}

static void draw_menu_duat(const render_ctx_t *c)
{
    draw_chrome(c, "DUAT // RED TEAM LAB", COL_CRIMSON_GLOW, true);
    char b0[24], b1[24], b2[24], b3[24];
    snprintf(b0, sizeof(b0), "OPEN:%u  PROBES:%u", c->rf->ap_open, c->rf->probe_count);
    snprintf(b1, sizeof(b1), "LAB: %s", c->rf->beacon_lab_active ? "TRANSMITTING" : "STANDBY");
    snprintf(b2, sizeof(b2), "SCAN: 2G:%u 5G:%u", c->rf->ap_2g, c->rf->ap_5g);
    snprintf(b3, sizeof(b3), BOARD_HAS_RF_HAT ? scales_rfhat_name(g_cfg.rfhat_slot) : "AP & DIAGNOSTICS");

    draw_tile(10,  30, 146, 86, COL_CRIMSON_GLOW, "1. RECON & PROBES",
              "AP security grader &", "client probe OSINT", b0, c->rf->ap_open > 0);
    draw_tile(164, 30, 146, 86, COL_CRIMSON, "2. IDS BEACON LAB",
              "Authorized benign test", "beacons (confirm req)", b1, c->rf->beacon_lab_active);
    draw_tile(10, 122, 146, 86, COL_GOLD, "3. FORCE RF SCAN",
              "Refresh nearby Wi-Fi", "targets immediately", b2, false);
    draw_tile(164, 122, 146, 86, COL_CYAN, BOARD_HAS_RF_HAT ? "4. NM-RF-HAT DIP" : "4. SYSTEM DECK",
              BOARD_HAS_RF_HAT ? "Cycle CC1101, nRF24," : "Web AP, LED Aura,",
              BOARD_HAS_RF_HAT ? "PN532 NFC, IR & 433"  : "SD card & simulator", b3, false);
}
#endif

/* =========================================================================
 * SCREEN 01: MA'AT BLUE TEAM — ANUBIS EYE RADAR & THREAT AUDIT
 * ========================================================================= */
static void draw_maat_radar(const render_ctx_t *c)
{
    draw_chrome(c, "MA'AT // EYE RADAR", COL_CYAN, true);
    int top_y = (BOARD_TIER == TIER_DECK) ? 26 : 14;
    int bot_y = (BOARD_TIER == TIER_DECK) ? SCREEN_H - 28 : SCREEN_H - 2;
    int h = bot_y - top_y;
    int rad = (h / 2) - 6;
    if (rad > 64) rad = 64;
    int cx = rad + 10;
    int cy = top_y + h / 2;

    gfx_circle(cx, cy, rad, COL_CYAN_DIM);
    gfx_circle(cx, cy, (rad * 2) / 3, COL_CYAN_DEEP);
    gfx_circle(cx, cy, rad / 3, COL_CYAN_DEEP);
    gfx_hline(cx - rad, cy, rad * 2 + 1, COL_CYAN_DEEP);
    gfx_vline(cx, cy - rad, rad * 2 + 1, COL_CYAN_DEEP);

    float sw = fmodf((float)c->now_ms * 0.15f, 360.0f);
    for (int tr = 0; tr < 10; tr++) {
        float a = (sw - tr * 4.5f) * (float)(M_PI / 180.0);
        uint8_t al = (uint8_t)(210 - tr * 20);
        uint16_t sc = (tr == 0) ? COL_CYAN_GLOW : COL_CYAN;
        for (int d = 3; d <= rad; d += 2) {
            gfx_px_a(cx + (int)(cosf(a) * d), cy + (int)(sinf(a) * d), sc, al);
        }
    }
    gfx_glow_dot(cx, cy, 2, COL_GOLD_BRIGHT, COL_CYAN);

    const rf_ble_t *top = NULL;
    for (int i = 0; i < RF_MAX_BLE; i++) {
        const rf_ble_t *t = &c->rf->ble[i];
        if (!t->last_ms) continue;
        if (!top || (t->kind != BLE_GENERIC && top->kind == BLE_GENERIC) || t->rssi > top->rssi) top = t;
        int norm = (t->rssi < -95) ? 0 : (t->rssi > -35 ? 60 : (t->rssi + 95));
        int dist = rad - 3 - (norm * (rad - 8)) / 60;
        float a = (float)t->angle_deg * (float)(M_PI / 180.0);
        int bx = cx + (int)(cosf(a) * dist), by = cy + (int)(sinf(a) * dist);
        if (t->kind == BLE_DRONE_RID) gfx_glow_dot(bx, by, 2, COL_GOLD_BRIGHT, COL_GOLD);
        else if (t->kind != BLE_GENERIC) gfx_glow_dot(bx, by, 2, COL_CRIMSON_GLOW, COL_CRIMSON);
        else gfx_fill_circle(bx, by, 1, COL_CYAN_GLOW);
    }

    int rx = cx + rad + 10;
    int rw = SCREEN_W - rx - 6;
    gfx_glass_card(rx, top_y + 2, rw, h - 4, COL_CYAN, c->rf->threat_score >= 50);
    gfx_printf(rx + 8, top_y + 8,  COL_CYAN_GLOW,    1, "THREAT : %02u", c->rf->threat_score);
    gfx_printf(rx + 8, top_y + 21, COL_BONE,         1, "BLE DEV: %02u", c->rf->ble_total);
    gfx_printf(rx + 8, top_y + 34, COL_CRIMSON_GLOW, 1, "TAGS   : %02u", c->rf->ble_trackers);
    gfx_printf(rx + 8, top_y + 47, COL_GOLD_BRIGHT,  1, "DRONES : %02u", c->rf->ble_drones);
    if (h > 70) {
        gfx_hline(rx + 6, top_y + 60, rw - 12, COL_CYAN_DIM);
        gfx_printf(rx + 8, top_y + 68, COL_BONE, 1, "2.4G:%02u  5G:%02u", c->rf->ap_2g, c->rf->ap_5g);
        gfx_printf(rx + 8, top_y + 82, c->rf->twin_anom ? COL_CRIMSON_GLOW : COL_GREEN,
                   1, "TWINS:%u  ANOM:%u", c->rf->twin_pairs, c->rf->twin_anom);
        gfx_printf(rx + 8, top_y + 96, c->rf->deauth_pps >= 8 ? COL_CRIMSON_GLOW : COL_ASH,
                   1, "DEAUTH: %u/s", c->rf->deauth_pps);
        if (top) {
            gfx_printf(rx + 8, top_y + 114, COL_GOLD_BRIGHT, 1, "TOP: %s %ddB", top->label, top->rssi);
        }
        gfx_fill_round_rect(rx + 8, top_y + h - 26, rw - 16, 18, 3, COL_VOID);
        gfx_round_rect(rx + 8, top_y + h - 26, rw - 16, 18, 3, COL_CYAN);
        gfx_text_center(rx + rw / 2, top_y + h - 21, "TAP: SPEC + CSI >", COL_CYAN_GLOW, 1);
    }
}

/* =========================================================================
 * SCREEN 02: MA'AT BLUE TEAM — DUAL-BAND SPECTRUM + CSI TOMB GUARD
 * ========================================================================= */
static void draw_maat_spec(const render_ctx_t *c)
{
    draw_chrome(c, "MA'AT // SPEC & CSI", COL_CYAN, true);
    int top_y = (BOARD_TIER == TIER_DECK) ? 26 : 14;
    int bot_y = (BOARD_TIER == TIER_DECK) ? SCREEN_H - 28 : SCREEN_H - 2;
    int h = bot_y - top_y;
    int spec_h = (h * 50) / 100;
    int spec_bot = top_y + spec_h;

    int mid_x = SCREEN_W / 2;
    gfx_text(6, top_y + 1, "2.4GHz SPECTRUM", COL_CRIMSON_GLOW, 1);
    gfx_text(mid_x + 6, top_y + 1, BOARD_HAS_5GHZ ? "5GHz UNII" : "CSI ENERGY", COL_CYAN, 1);
    gfx_vline(mid_x, top_y, spec_h, COL_GOLD_DIM);

    int bw2 = (mid_x - 10) / RF_SPEC_2G_BINS;
    if (bw2 < 3) bw2 = 3;
    for (int i = 0; i < RF_SPEC_2G_BINS; i++) {
        int bh = 2 + (c->rf->spec_2g[i] * (spec_h - 14)) / 100;
        int bx = 6 + i * bw2;
        gfx_grad_v(bx, spec_bot - bh, bw2 - 1, bh, COL_GOLD_BRIGHT, COL_CRIMSON_DIM);
    }
    int bw5 = (SCREEN_W - mid_x - 10) / RF_SPEC_5G_BINS;
    if (bw5 < 3) bw5 = 3;
    for (int i = 0; i < RF_SPEC_5G_BINS; i++) {
        int v = BOARD_HAS_5GHZ ? c->rf->spec_5g[i] : c->rf->csi_wave[(i * RF_CSI_WAVE_LEN) / RF_SPEC_5G_BINS];
        int bh = 2 + (v * (spec_h - 14)) / 100;
        int bx = mid_x + 6 + i * bw5;
        gfx_grad_v(bx, spec_bot - bh, bw5 - 1, bh, COL_GOLD_BRIGHT, COL_CYAN_DIM);
    }

    int cy0 = spec_bot + 4;
    int ch = bot_y - cy0 - 2;
    gfx_glass_card(6, cy0, SCREEN_W - 12, ch, c->rf->csi_breach ? COL_CRIMSON_GLOW : COL_CYAN, c->rf->csi_breach);
    int ty = cy0 + ch - 4 - (c->rf->csi_thresh * (ch - 14)) / 100;
    for (int x = 10; x < SCREEN_W - 12; x += 6) gfx_hline(x, ty, 3, COL_GOLD);

    int px = -1, py = -1;
    for (int i = 0; i < RF_CSI_WAVE_LEN; i++) {
        int wx = 10 + (i * (SCREEN_W - 22)) / (RF_CSI_WAVE_LEN - 1);
        int wy = cy0 + ch - 4 - (c->rf->csi_wave[i] * (ch - 14)) / 100;
        if (px >= 0) gfx_line(px, py, wx, wy, c->rf->csi_wave[i] >= c->rf->csi_thresh ? COL_GOLD_BRIGHT : COL_CRIMSON_GLOW);
        px = wx; py = wy;
    }
    gfx_printf(12, cy0 + 4, c->rf->csi_breach ? COL_CRIMSON_GLOW : COL_GREEN, 1,
               "CSI TOMB: %s %02u%%  (TAP TO ARM)",
               c->rf->csi_breach ? "BREACH!" : (c->rf->csi_armed ? "ARMED" : "IDLE"),
               c->rf->csi_motion);
}

/* =========================================================================
 * SCREEN 03: FREQ — CAMELOT WHEEL, GLOWING PIANO & LIVE BPM/DROP
 * ========================================================================= */
static void draw_freq_scales(const render_ctx_t *c)
{
    uint16_t acc = c->fq->drop_now ? COL_GOLD_BRIGHT : (c->fq->beat_hit ? COL_CRIMSON_GLOW : COL_VIOLET);
    draw_chrome(c, "MERET // CAMELOT & PIANO", acc, true);
    int top_y = (BOARD_TIER == TIER_DECK) ? 26 : 14;
    int bot_y = (BOARD_TIER == TIER_DECK) ? SCREEN_H - 28 : SCREEN_H - 2;
    (void)bot_y;

    uint8_t m1, p1, rel;
    freq_harmonic_neighbors(c->fq->camelot_idx, &m1, &p1, &rel);

#if BOARD_TIER == TIER_DECK
    draw_camelot_wheel(72, top_y + 62, 52, c->fq->camelot_idx, c->fq->beat_hit);
    gfx_text_center(72, top_y + 120, "TAP WHEEL: KEY+", COL_ASH, 1);

    /* Top-right BPM + Key + Harmonic Mix Card (Tap here = Tap Tempo!) */
    gfx_glass_card(138, top_y + 2, 174, 80, acc, c->fq->beat_hit || c->fq->drop_now);
    gfx_printf(146, top_y + 8, COL_GOLD_BRIGHT, 3, "%.0f", (float)c->fq->bpm_x10 * 0.1f);
    gfx_text(204, top_y + 10, "BPM", COL_ASH, 1);
    gfx_text(204, top_y + 22, freq_phrase_name(c->fq->phrase),
             c->fq->drop_now ? COL_GOLD_BRIGHT : COL_CRIMSON_GLOW, 1);
    gfx_text_right(306, top_y + 10, freq_source_name(c->fq->source), COL_CYAN, 1);

    gfx_printf(146, top_y + 40, COL_BONE, 1, "KEY: %s (%s) %u%%",
               freq_key_name(c->fq->camelot_idx), freq_camelot_code(c->fq->camelot_idx), c->fq->key_conf);
    gfx_printf(146, top_y + 52, COL_CYAN_GLOW, 1, "MIX: %s  %s  %s",
               freq_camelot_code(m1), freq_camelot_code(p1), freq_camelot_code(rel));

    int spl_w = (c->fq->spl * 158) / 100;
    gfx_fill_rect(146, top_y + 66, 158, 8, COL_VOID);
    gfx_grad_h(146, top_y + 66, spl_w, 8, COL_GREEN, (c->fq->spl > 82) ? COL_CRIMSON_GLOW : COL_GOLD_BRIGHT);
    gfx_rect(146, top_y + 66, 158, 8, COL_BORDER);

    /* Middle-right 12-Band EQ */
    for (int i = 0; i < FREQ_EQ_BINS; i++) {
        int bh = 2 + (c->fq->eq[i] * 40) / 100;
        gfx_grad_v(140 + i * 14, top_y + 130 - bh, 11, bh, COL_GOLD_BRIGHT, COL_VIOLET);
    }

    /* Bottom Piano Strip + Touch TAG ID Button */
    draw_piano_scale(8, top_y + 138, 216, 42, c->fq->scale_mask, c->fq->chroma);
    gfx_glass_card(230, top_y + 138, 82, 42, COL_GOLD, c->fq->tag_count > 0);
    gfx_text_center(271, top_y + 146, "TAG ID", COL_GOLD_BRIGHT, 1);
    gfx_printf(243, top_y + 162, COL_BONE, 1, "SET:%02u", c->fq->tag_count);

#elif BOARD_TIER == TIER_COMPACT
    draw_camelot_wheel(48, top_y + 46, 40, c->fq->camelot_idx, c->fq->beat_hit);
    gfx_glass_card(96, top_y + 2, 140, 62, acc, c->fq->beat_hit);
    gfx_printf(102, top_y + 7, COL_GOLD_BRIGHT, 2, "%.0f", (float)c->fq->bpm_x10 * 0.1f);
    gfx_text(146, top_y + 9, "BPM", COL_ASH, 1);
    gfx_text_right(232, top_y + 9, freq_phrase_name(c->fq->phrase), COL_CRIMSON_GLOW, 1);
    gfx_printf(102, top_y + 28, COL_CYAN_GLOW, 1, "MIX:%s %s %s",
               freq_camelot_code(m1), freq_camelot_code(p1), freq_camelot_code(rel));
    gfx_printf(102, top_y + 40, COL_BONE, 1, "%s TAGS:%u", freq_source_name(c->fq->source), c->fq->tag_count);
    int sw = (c->fq->spl * 128) / 100;
    gfx_grad_h(102, top_y + 52, sw, 6, COL_GREEN, COL_CRIMSON_GLOW);

    draw_piano_scale(96, top_y + 68, 140, 24, c->fq->scale_mask, c->fq->chroma);
    for (int i = 0; i < FREQ_EQ_BINS; i++) {
        int bh = 2 + (c->fq->eq[i] * 22) / 100;
        gfx_grad_v(8 + i * 7, bot_y - 2 - bh, 5, bh, COL_GOLD_BRIGHT, COL_VIOLET);
    }

#else
    draw_camelot_wheel(30, top_y + 30, 25, c->fq->camelot_idx, c->fq->beat_hit);
    gfx_printf(62, top_y + 2, COL_GOLD_BRIGHT, 2, "%.0f", (float)c->fq->bpm_x10 * 0.1f);
    gfx_text(104, top_y + 4, "BPM", COL_ASH, 1);
    gfx_text_right(157, top_y + 4, freq_phrase_name(c->fq->phrase), COL_CRIMSON_GLOW, 1);
    gfx_printf(62, top_y + 21, COL_CYAN, 1, "MIX:%s %s %s",
               freq_camelot_code(m1), freq_camelot_code(p1), freq_camelot_code(rel));
    for (int i = 0; i < FREQ_EQ_BINS; i++) {
        int bh = 2 + (c->fq->eq[i] * 18) / 100;
        gfx_grad_v(62 + i * 8, top_y + 50 - bh, 6, bh, COL_GOLD_BRIGHT, COL_VIOLET);
    }
    draw_piano_scale(62, top_y + 53, 96, 11, c->fq->scale_mask, c->fq->chroma);
#endif
}

/* =========================================================================
 * DEDICATED TRACKID SETLIST & BEAT-COMMANDER MESH HUB (320x240)
 * ========================================================================= */
#if BOARD_TIER == TIER_DECK
static void draw_freq_trackid(const render_ctx_t *c)
{
    draw_chrome(c, "MERET // TRACKID & MESH", COL_GOLD, true);
    int top_y = 28;

    /* Left: Tagged Setlist Log */
    gfx_glass_card(8, top_y, 176, 180, COL_GOLD, false);
    gfx_printf(16, top_y + 8, COL_GOLD_BRIGHT, 1, "TRACKID LOG (%u/%u)", c->fq->tag_count, TRACKID_LOG_MAX);
    gfx_hline(14, top_y + 20, 164, COL_GOLD_DIM);
    if (c->fq->tag_count == 0) {
        gfx_text(16, top_y + 42, "NO TRACKS TAGGED YET", COL_ASH, 1);
        gfx_text(16, top_y + 58, "TAP BELOW TO BOOKMARK", COL_BONE, 1);
        gfx_text(16, top_y + 72, "CURRENT BPM & KEY!", COL_BONE, 1);
    } else {
        int start = (c->fq->tag_count > 6) ? (c->fq->tag_count - 6) : 0;
        for (int i = start; i < c->fq->tag_count; i++) {
            const trackid_tag_t *t = &c->fq->tags[i];
            int row = i - start;
            gfx_printf(16, top_y + 28 + row * 19, COL_BONE, 1, "#%02d %.0f %s %-3s %s",
                       i + 1, (float)t->bpm_x10 * 0.1f,
                       freq_camelot_code(t->camelot_idx), freq_key_name(t->camelot_idx),
                       freq_phrase_name((freq_phrase_t)t->phrase));
        }
    }
    gfx_fill_round_rect(16, top_y + 148, 160, 24, 3, COL_CARD_HI);
    gfx_round_rect(16, top_y + 148, 160, 24, 3, COL_GOLD_BRIGHT);
    gfx_text_center(96, top_y + 156, "+ TAG CURRENT TRACK", COL_GOLD_BRIGHT, 1);

    /* Right: Beat-Commander ESP-NOW Mesh & Audio Source Status */
    gfx_glass_card(190, top_y, 122, 180, COL_VIOLET, c->fq->mesh_rx_locked);
    gfx_text(198, top_y + 8, "BEAT MESH", COL_CYAN_GLOW, 1);
    gfx_hline(196, top_y + 20, 110, COL_VIOLET);
    gfx_printf(198, top_y + 28, COL_BONE, 1, "SRC : %s", freq_source_name(c->fq->source));
    gfx_printf(198, top_y + 44, c->fq->mesh_rx_locked ? COL_GREEN : COL_ASH, 1,
               "LOCK: %s", c->fq->mesh_rx_locked ? "SYNCED!" : "WAITING");
    gfx_printf(198, top_y + 60, COL_BONE, 1, "PKTS: %lu", (unsigned long)c->fq->mesh_rx_pkts);
    gfx_printf(198, top_y + 76, COL_GOLD_BRIGHT, 1, "BPM : %.1f", (float)c->fq->bpm_x10 * 0.1f);
    gfx_printf(198, top_y + 92, COL_CRIMSON_GLOW, 1, "KEY : %s %s",
               freq_camelot_code(c->fq->camelot_idx), freq_key_name(c->fq->camelot_idx));

    gfx_fill_round_rect(198, top_y + 118, 106, 24, 3, COL_CARD_HI);
    gfx_round_rect(198, top_y + 118, 106, 24, 3, COL_CYAN);
    gfx_text_center(251, top_y + 126, c->rf->ap_running ? "STOP WEB AP" : "OPEN WEB AP", COL_CYAN_GLOW, 1);

    gfx_fill_round_rect(198, top_y + 148, 106, 24, 3, COL_CARD_HI);
    gfx_round_rect(198, top_y + 148, 106, 24, 3, COL_GOLD);
    gfx_text_center(251, top_y + 156, "AUDIO GUIDE?", COL_GOLD_BRIGHT, 1);
}
#endif

/* =========================================================================
 * SCREEN 04: DUAT RED TEAM LAB (Posture, Probes, Beacon Lab & NM-RF-HAT)
 * ========================================================================= */
static void draw_duat_lab(const render_ctx_t *c)
{
    draw_chrome(c, "DUAT // AUDIT LAB", COL_CRIMSON_GLOW, true);
    int top_y = (BOARD_TIER == TIER_DECK) ? 26 : 14;
    int bot_y = (BOARD_TIER == TIER_DECK) ? SCREEN_H - 28 : SCREEN_H - 2;
    int h = bot_y - top_y;

#if BOARD_TIER == TIER_DECK
    gfx_glass_card(8, top_y + 2, 150, h - 4, COL_CRIMSON, c->rf->ap_open > 0);
    gfx_printf(14, top_y + 8, COL_GOLD_BRIGHT, 1, "TARGETS (OPEN:%u)", c->rf->ap_open);
    int row = 0;
    for (int i = 0; i < RF_MAX_APS && row < 8; i++) {
        const rf_ap_t *a = &c->rf->aps[i];
        if (!a->last_ms) continue;
        uint16_t tc = (a->auth_lvl == 0) ? COL_CRIMSON_GLOW : (a->band ? COL_CYAN : COL_BONE);
        char s11[12]; strncpy(s11, a->ssid[0] ? a->ssid : "<hidden>", 11); s11[11] = '\0';
        gfx_printf(14, top_y + 23 + row * 19, tc, 1, "%-11s %s %ddB",
                   s11, a->auth_lvl == 0 ? "OPN" : (a->band ? "5G " : "2G "), a->rssi);
        row++;
    }
    if (row == 0) gfx_text(16, top_y + 38, "SCANNING BANDS...", COL_ASH, 1);

    gfx_glass_card(164, top_y + 2, 148, 94, COL_GOLD, false);
    gfx_printf(170, top_y + 8, COL_GOLD_BRIGHT, 1, "PROBES OSINT (%u)", c->rf->probe_count);
    for (int i = 0; i < c->rf->probe_count && i < 5; i++) {
        char p18[19]; strncpy(p18, c->rf->probes[i].ssid, 18); p18[18] = '\0';
        gfx_printf(170, top_y + 22 + i * 14, COL_BONE, 1, "> %s", p18);
    }

    gfx_glass_card(164, top_y + 102, 148, h - 104, COL_CRIMSON_GLOW, c->rf->beacon_lab_active);
#if BOARD_HAS_RF_HAT
    gfx_text(170, top_y + 109, "NM-RF-HAT DIP", COL_GOLD_BRIGHT, 1);
    gfx_text(170, top_y + 125, scales_rfhat_name(g_cfg.rfhat_slot), COL_CYAN_GLOW, 1);
    gfx_text(170, top_y + 144, "TAP HERE: CYCLE DIP", COL_ASH, 1);
#else
    gfx_text(170, top_y + 109, "IDS BEACON LAB", COL_GOLD_BRIGHT, 1);
    gfx_printf(170, top_y + 125, c->rf->beacon_lab_active ? COL_CRIMSON_GLOW : COL_ASH, 1,
               "%s (TX:%lu)", c->rf->beacon_lab_active ? "TRANSMITTING" : "STANDBY",
               (unsigned long)c->rf->beacon_lab_tx);
    gfx_text(170, top_y + 144, "TAP HERE: ARM/STOP", COL_GOLD, 1);
#endif

#else
    gfx_glass_card(3, top_y + 1, SCREEN_W - 6, h - 3, COL_CRIMSON, c->rf->beacon_lab_active);
    gfx_printf(8, top_y + 5, COL_CRIMSON_GLOW, 1, "OPEN:%u  2G:%u 5G:%u",
               c->rf->ap_open, c->rf->ap_2g, c->rf->ap_5g);
    gfx_printf(8, top_y + 17, COL_GOLD_BRIGHT, 1, "PROBES:%u  LAB:%s",
               c->rf->probe_count, c->rf->beacon_lab_active ? "TX" : "OFF");
    if (c->rf->probe_count > 0) {
        gfx_printf(8, top_y + 29, COL_BONE, 1, "> %s", c->rf->probes[c->rf->probe_count - 1].ssid);
    } else {
        gfx_text(8, top_y + 29, "LISTENING PROBES...", COL_ASH, 1);
    }
    gfx_text(8, bot_y - 12, "2xCLK: IDS BEACON LAB", COL_ASH, 1);
#endif
}

/* =========================================================================
 * SCREEN 05: SYSTEM DECK (Web AP, LED Aura, Flip, Simulator & SD Status)
 * ========================================================================= */
static void draw_system(const render_ctx_t *c)
{
    draw_chrome(c, "SCALEWATCH // SYSTEM", COL_GOLD, true);
    int top_y = (BOARD_TIER == TIER_DECK) ? 26 : 14;
    int bot_y = (BOARD_TIER == TIER_DECK) ? SCREEN_H - 28 : SCREEN_H - 2;
    int h = bot_y - top_y;
    (void)h;

#if BOARD_TIER == TIER_DECK
    /* Top Info Card */
    gfx_glass_card(8, top_y + 2, 304, 102, COL_GOLD, c->rf->ap_running);
    gfx_printf(16, top_y + 10, COL_CYAN_GLOW,   1, "BOARD : %s", BOARD_NAME);
    if (c->rf->ap_running) {
        gfx_printf(16, top_y + 26, COL_GREEN, 1, "WI-FI : %s / %s",
                   rf_scales_ap_ssid(), rf_scales_ap_password());
    } else {
        gfx_printf(16, top_y + 26, COL_BONE, 1, "RADIO : SENTINEL + BEAT MESH");
    }
    gfx_printf(16, top_y + 42, COL_GOLD_BRIGHT, 1, "AURA  : %s", scales_aura_name(g_cfg.aura_mode));
    gfx_printf(16, top_y + 58, COL_CRIMSON_GLOW,1, "DEMO  : %s", rf_scales_sim_name(c->rf->sim_mode));
    gfx_printf(16, top_y + 74, COL_ASH,         1, "SD    : %s (%lu REC)   MESH RX: %lu",
               c->rf->sd_mounted ? "MOUNTED" : "RAM ONLY",
               (unsigned long)c->rf->sd_records, (unsigned long)c->fq->mesh_rx_pkts);

    /* 4 Direct Touch Action Buttons along bottom */
    const char *bl[4] = {
        c->rf->ap_running ? "STOP AP" : "OPEN AP",
        "LED AURA",
        "CYCLE SIM",
        "FLIP 180"
    };
    uint16_t bc[4] = { COL_CYAN, COL_VIOLET, COL_CRIMSON_GLOW, COL_GOLD_BRIGHT };
    for (int i = 0; i < 4; i++) {
        int bx = 8 + i * 77;
        gfx_glass_card(bx, top_y + 114, 73, 64, bc[i], (i == 0 && c->rf->ap_running));
        gfx_text_center(bx + 36, top_y + 136, bl[i], COL_WHITE, 1);
        gfx_text_center(bx + 36, top_y + 152, "TAP", bc[i], 1);
    }
#else
    int sp = 11;
    gfx_glass_card(4, top_y + 2, SCREEN_W - 8, h - 4, COL_GOLD, c->rf->ap_running);
    gfx_printf(10, top_y + 8,          COL_CYAN,        1, "BOARD: %s", BOARD_NAME);
    if (c->rf->ap_running) {
        gfx_printf(10, top_y + 8 + sp, COL_GREEN, 1, "WIFI : %s", rf_scales_ap_password());
    } else {
        gfx_printf(10, top_y + 8 + sp, COL_BONE, 1, "WEB  : SENTINEL+MESH");
    }
    gfx_printf(10, top_y + 8 + sp * 2, COL_GOLD_BRIGHT, 1, "AURA : %s", scales_aura_name(g_cfg.aura_mode));
    gfx_printf(10, top_y + 8 + sp * 3, COL_CRIMSON_GLOW,1, "SIM  : %s", rf_scales_sim_name(c->rf->sim_mode));
    if (h > 64) {
        gfx_printf(10, top_y + 8 + sp * 4, COL_ASH, 1, "SD   : %s (%lu)",
                   c->rf->sd_mounted ? "MOUNTED" : "RAM ONLY", (unsigned long)c->rf->sd_records);
        gfx_printf(10, top_y + 8 + sp * 5, COL_ASH, 1, "MESH : %lu RX  RST:%u",
                   (unsigned long)c->fq->mesh_rx_pkts, c->rf->reset_reason);
    }
#endif
}

/* =========================================================================
 * INTERACTIVE POP-UP INSTRUCTION & CONFIRMATION MODALS
 * ========================================================================= */
static void draw_popup_overlay(void)
{
    if (s_popup == POPUP_NONE) return;

#if BOARD_TIER == TIER_DECK
    int mx = 16, my = 28, mw = 288, mh = 184;
    /* Dimmed outer border halo + solid obsidian dialog card */
    gfx_fill_round_rect(mx - 2, my - 2, mw + 4, mh + 4, 6, COL_VOID);
    uint16_t acc = (s_popup == POPUP_CONFIRM_LAB) ? COL_CRIMSON_GLOW : COL_GOLD_BRIGHT;
    gfx_glass_card(mx, my, mw, mh, acc, true);
    gfx_grad_h(mx + 2, my + 2, mw - 4, 24, COL_CARD_HI, COL_VOID);
    gfx_hline(mx + 2, my + 26, mw - 4, acc);

    if (s_popup == POPUP_CONFIRM_LAB) {
        gfx_text_center(160, my + 10, "DUAT // AUTHORIZED LAB CHECK", COL_CRIMSON_GLOW, 1);
        gfx_text(mx + 14, my + 38, "IDS Beacon Lab transmits benign", COL_BONE, 1);
        gfx_text(mx + 14, my + 52, "test SSIDs (OBSIDIA-LAB)", COL_BONE, 1);
        gfx_text(mx + 14, my + 66, "to verify your Blue Team sensors.", COL_BONE, 1);
        gfx_text(mx + 14, my + 90, "Use ONLY on networks & gear you", COL_GOLD_BRIGHT, 1);
        gfx_text(mx + 14, my + 104, "own or have permission to test.", COL_GOLD_BRIGHT, 1);

        /* Two big touch buttons: [ CANCEL ] and [ ARM / TOGGLE ] */
        gfx_fill_round_rect(mx + 16, my + 136, 118, 32, 4, COL_CARD);
        gfx_round_rect(mx + 16, my + 136, 118, 32, 4, COL_ASH);
        gfx_text_center(mx + 75, my + 148, "CANCEL", COL_BONE, 1);

        gfx_fill_round_rect(mx + 154, my + 136, 118, 32, 4, COL_CRIMSON_DIM);
        gfx_round_rect(mx + 154, my + 136, 118, 32, 4, COL_CRIMSON_GLOW);
        gfx_text_center(mx + 213, my + 148, "ARM & TOGGLE", COL_WHITE, 1);
        return;
    }

    /* Context-sensitive Instruction Guide per screen */
    const char *hdr = "GUIDE // SCALEWATCH";
    const char *lines[6] = {0};

    switch (s_scr) {
        case SCR_HOME:
            hdr = "GUIDE // SCALES OF ANUBIS";
            lines[0] = "LEFT PAN  (MA'AT): Blue Team RF";
            lines[1] = "  radar, 2.4/5G spec & CSI guard.";
            lines[2] = "CENTER    (MERET): Musical Scales,";
            lines[3] = "  Camelot key, piano & BPM sync.";
            lines[4] = "RIGHT PAN (DUAT) : Red Team recon,";
            lines[5] = "  probe OSINT & authorized lab.";
            break;
        case SCR_MENU_MAAT:
        case SCR_MAAT_RADAR:
            hdr = "GUIDE // MA'AT BLUE TEAM";
            lines[0] = "EYE RADAR plots nearby BLE devices:";
            lines[1] = "  RED  = AirTag/Tile/Flipper tags";
            lines[2] = "  GOLD = Drone Remote ID (UAV)";
            lines[3] = "  CYAN = General BLE signals";
            lines[4] = "Tap the right card to switch into";
            lines[5] = "Dual-Band Spectrum + CSI Guard.";
            break;
        case SCR_MAAT_SPEC:
            hdr = "GUIDE // SPECTRUM & CSI";
            lines[0] = "TOP: Live Wi-Fi channel activity";
            lines[1] = "  (2.4GHz + 5GHz on C5 boards).";
            lines[2] = "BOTTOM: CSI Tomb Guard measures";
            lines[3] = "  RF reflections for room motion.";
            lines[4] = "Tap the bottom CSI waveform card";
            lines[5] = "anytime to ARM or DISARM alerts.";
            break;
        case SCR_MENU_FREQ:
        case SCR_FREQ_TRACKID:
            hdr = "GUIDE // MUSIC & BEAT SYNC";
            lines[0] = "3 WAYS TO FEED LIVE MUSIC:";
            lines[1] = "1. Power on T-Deck or StickS3 mic";
            lines[2] = "   -> auto-syncs via ESP-NOW mesh!";
            lines[3] = "2. Tap TEMPO on screen for live";
            lines[4] = "   booth BPM & Camelot mixing.";
            lines[5] = "3. Open Web AP for remote control.";
            break;
        case SCR_FREQ_SCALES:
            hdr = "GUIDE // CAMELOT & PIANO";
            lines[0] = "WHEEL: Gold=Key, Cyan=+-1 Mix,";
            lines[1] = "  Violet=Relative Major/Minor.";
            lines[2] = "PIANO: Lit keys show notes in key!";
            lines[3] = "TAP WHEEL -> step Camelot key.";
            lines[4] = "TAP BPM CARD -> Tap-Tempo beat.";
            lines[5] = "TAP TAG ID -> save to Setlist.";
            break;
        case SCR_MENU_DUAT:
        case SCR_DUAT_LAB:
            hdr = "GUIDE // DUAT RED TEAM";
            lines[0] = "TARGETS: Grades nearby Wi-Fi APs";
            lines[1] = "  (RED = OPEN/weak security).";
            lines[2] = "PROBES: Live SSIDs client devices";
            lines[3] = "  are searching for over the air.";
            lines[4] = "LAB: Tap bottom-right card to arm";
            lines[5] = "  IDS test beacons or NM-RF-HAT.";
            break;
        default:
            hdr = "GUIDE // SYSTEM DECK";
            lines[0] = "OPEN AP: Wi-Fi 'OBSIDIA' (WPA2,";
            lines[1] = "  pass on SYSTEM) 192.168.4.1";
            lines[2] = "LED AURA: Cycles RGB light modes.";
            lines[3] = "CYCLE SIM: Runs demo alerts so";
            lines[4] = "  you can preview every threat UI.";
            lines[5] = "FLIP 180: Rotates screen + touch.";
            break;
    }

    gfx_text_center(160, my + 10, hdr, COL_GOLD_BRIGHT, 1);
    for (int i = 0; i < 6; i++) {
        if (lines[i]) gfx_text(mx + 12, my + 36 + i * 16, lines[i], (i % 2 == 0) ? COL_BONE : COL_CYAN_GLOW, 1);
    }

    gfx_fill_round_rect(mx + 54, my + 142, 180, 28, 4, COL_CARD_HI);
    gfx_round_rect(mx + 54, my + 142, 180, 28, 4, COL_GOLD_BRIGHT);
    gfx_text_center(160, my + 152, "GOT IT  (TAP TO CLOSE)", COL_GOLD_BRIGHT, 1);
#else
    /* Compact / Micro concise help overlay */
    int mx = 6, my = 8, mw = SCREEN_W - 12, mh = SCREEN_H - 16;
    gfx_glass_card(mx, my, mw, mh, COL_GOLD_BRIGHT, true);
    gfx_text_center(SCREEN_W / 2, my + 6, "SCALEWATCH GUIDE", COL_GOLD_BRIGHT, 1);
    gfx_text(mx + 8, my + 20, "1x: NEXT  2x: ACTION", COL_BONE, 1);
    gfx_text(mx + 8, my + 34, "HOLD: WEB AP 192.168.4.1", COL_CYAN, 1);
    gfx_text_center(SCREEN_W / 2, my + mh - 14, "[PRESS TO CLOSE]", COL_GOLD_BRIGHT, 1);
#endif
}

static void draw_scene_cb(void *arg)
{
    const render_ctx_t *c = (const render_ctx_t *)arg;
    gfx_clear(COL_VOID);

    switch (s_scr) {
        case SCR_HOME:         draw_home(c);         break;
        case SCR_MAAT_RADAR:   draw_maat_radar(c);   break;
        case SCR_MAAT_SPEC:    draw_maat_spec(c);    break;
        case SCR_FREQ_SCALES:  draw_freq_scales(c);  break;
        case SCR_DUAT_LAB:     draw_duat_lab(c);     break;
        case SCR_SYSTEM:       draw_system(c);       break;
#if BOARD_TIER == TIER_DECK
        case SCR_MENU_MAAT:    draw_menu_maat(c);    break;
        case SCR_MENU_FREQ:    draw_menu_freq(c);    break;
        case SCR_MENU_DUAT:    draw_menu_duat(c);    break;
        case SCR_FREQ_TRACKID: draw_freq_trackid(c); break;
#endif
        default:               draw_home(c);         break;
    }

    draw_popup_overlay();

    if (s_toast[0] && c->now_ms < s_toast_until) {
        int tw = (int)strlen(s_toast) * 6 + 16;
        if (tw > SCREEN_W - 8) tw = SCREEN_W - 8;
        int tx = (SCREEN_W - tw) / 2;
        int ty = (SCREEN_H - 22) / 2;
        gfx_fill_round_rect(tx, ty, tw, 22, 3, COL_VOID);
        gfx_round_rect(tx, ty, tw, 22, 3, COL_GOLD_BRIGHT);
        gfx_text_center(SCREEN_W / 2, ty + 7, s_toast, COL_GOLD_BRIGHT, 1);
    }
}

void scales_ui_render(const rf_state_t *rf, const freq_state_t *fq, uint32_t now_ms)
{
    render_ctx_t c = { .rf = rf, .fq = fq, .now_ms = now_ms };
    gfx_render_frame(draw_scene_cb, &c);
}

/* =========================================================================
 * UNIFIED INPUT HANDLER (Interactive Scales Menu + Pop-Ups + Buttons + KB)
 * ========================================================================= */
void scales_ui_handle_input(const input_event_t *ev)
{
    if (!ev || ev->type == IN_NONE) return;

    /* 1. Handle Active Modal Pop-Up First */
    if (s_popup != POPUP_NONE) {
        if (s_popup == POPUP_CONFIRM_LAB && ev->type == IN_TAP) {
            if (ev->x >= 160 && ev->y >= 150) {
                s_popup = POPUP_NONE;
                rf_scales_toggle_beacon_lab();
                scales_ui_toast("IDS BEACON TOGGLED", 1100);
            } else {
                s_popup = POPUP_NONE;
                scales_ui_toast("CANCELLED", 700);
            }
            return;
        }
        s_popup = POPUP_NONE;
        return;
    }

    if (ev->type == IN_HOME) {
        s_scr = SCR_HOME;
        return;
    }
    if (ev->type == IN_NEXT) {
        /* Clean 6-screen loop on button-only Micro/Compact boards */
        int cur = (s_scr < 6) ? (int)s_scr : 0;
        s_scr = (scales_screen_t)((cur + 1) % 6);
        return;
    }
    if (ev->type == IN_PREV) {
        int cur = (s_scr < 6) ? (int)s_scr : 0;
        s_scr = (scales_screen_t)((cur + 5) % 6);
        return;
    }
    if (ev->type == IN_HOLD) {
        bool next_ap = !g_cfg.ap_enabled;
        rf_scales_set_ap(next_ap);
        scales_ui_toast(next_ap ? "WEB AP: OBSIDIA" : "SENTINEL+MESH", 1400);
        return;
    }
    if (ev->type == IN_KEY) {
        if (ev->key == '1') s_scr = (BOARD_TIER == TIER_DECK) ? SCR_MENU_MAAT : SCR_MAAT_RADAR;
        else if (ev->key == '2') s_scr = (BOARD_TIER == TIER_DECK) ? SCR_MENU_FREQ : SCR_FREQ_SCALES;
        else if (ev->key == '3') s_scr = (BOARD_TIER == TIER_DECK) ? SCR_MENU_DUAT : SCR_DUAT_LAB;
        else if (ev->key == '?' || ev->key == 'h' || ev->key == 'H') s_popup = POPUP_HELP;
        else if (ev->key == '0' || ev->key == 27 || ev->key == 8) s_scr = SCR_HOME;
        else if (ev->key == ' ') { freq_tap_tempo(); scales_ui_toast("TAP TEMPO", 600); }
        else if (ev->key == 't' || ev->key == 'T') {
            freq_tag_trackid();
            static freq_state_t fq_tmp; freq_engine_get_state(&fq_tmp);
            sd_store_log_trackid(&fq_tmp);
            scales_ui_toast("TRACKID TAGGED!", 1100);
        }
        return;
    }

    if (ev->type == IN_TAP) {
#if BOARD_TIER == TIER_DECK
        /* Top Chrome Bar (y < 26) */
        if (ev->y < 26) {
            if (ev->x >= 288) {
                s_popup = POPUP_HELP;
                return;
            }
            if (s_scr == SCR_HOME && ev->x >= 246 && ev->x < 288) {
                s_scr = SCR_SYSTEM;
                return;
            }
            if (s_scr != SCR_HOME && ev->x <= 72) {
                s_scr = parent_screen_for(s_scr);
                return;
            }
            return;
        }

        /* Persistent Bottom 4-Tab Dock on all non-Home screens */
        if (s_scr != SCR_HOME && ev->y >= SCREEN_H - 28) {
            int tab = ev->x / 80;
            if (tab == 0)      s_scr = SCR_HOME;
            else if (tab == 1) s_scr = (s_scr == SCR_MENU_MAAT) ? SCR_MAAT_RADAR : SCR_MENU_MAAT;
            else if (tab == 2) s_scr = (s_scr == SCR_MENU_FREQ) ? SCR_FREQ_SCALES : SCR_MENU_FREQ;
            else               s_scr = (s_scr == SCR_MENU_DUAT) ? SCR_DUAT_LAB : SCR_MENU_DUAT;
            return;
        }

        /* --- SCR_HOME: Tap Left Scale Pan (MA'AT), Center Fulcrum (FREQ), or Right Pan (DUAT) --- */
        if (s_scr == SCR_HOME) {
            if (ev->y >= 220) {
                s_popup = POPUP_HELP;
                return;
            }
            /* Upper scales graphic (x=96..312, y=26..122) OR lower 3 cards (y=124..218) */
            if (ev->y < 124) {
                if (ev->x < 96) {
                    s_popup = POPUP_HELP; /* Tapping Anubis crest opens welcome guide */
                } else if (ev->x < 174) {
                    s_tilt_bias = -14.0f; s_scr = SCR_MENU_MAAT;
                } else if (ev->x < 238) {
                    s_tilt_bias = 0.0f;   s_scr = SCR_MENU_FREQ;
                } else {
                    s_tilt_bias = 14.0f;  s_scr = SCR_MENU_DUAT;
                }
            } else {
                if (ev->x < 108)      { s_tilt_bias = -14.0f; s_scr = SCR_MENU_MAAT; }
                else if (ev->x < 212) { s_tilt_bias = 0.0f;   s_scr = SCR_MENU_FREQ; }
                else                  { s_tilt_bias = 14.0f;  s_scr = SCR_MENU_DUAT; }
            }
            return;
        }

        /* --- PILLAR 2x2 MENUS --- */
        if (s_scr == SCR_MENU_MAAT) {
            bool right = (ev->x >= 160), bot = (ev->y >= 118);
            if (!bot && !right)      s_scr = SCR_MAAT_RADAR;
            else if (!bot && right)  s_scr = SCR_MAAT_SPEC;
            else if (bot && !right)  { rf_scales_cycle_sim(); scales_ui_toast("SIM CYCLED", 900); }
            else                     s_scr = SCR_SYSTEM;
            return;
        }
        if (s_scr == SCR_MENU_FREQ) {
            bool right = (ev->x >= 160), bot = (ev->y >= 118);
            if (!bot && !right)      s_scr = SCR_FREQ_SCALES;
            else if (!bot && right)  s_scr = SCR_FREQ_TRACKID;
            else if (bot && !right)  { freq_tap_tempo(); scales_ui_toast("TAP TEMPO!", 550); }
            else                     s_popup = POPUP_HELP;
            return;
        }
        if (s_scr == SCR_MENU_DUAT) {
            bool right = (ev->x >= 160), bot = (ev->y >= 118);
            if (!bot && !right)      s_scr = SCR_DUAT_LAB;
            else if (!bot && right)  s_popup = POPUP_CONFIRM_LAB;
            else if (bot && !right)  { rf_scales_request_scan(); scales_ui_toast("SCANNING RF...", 900); }
            else {
#if BOARD_HAS_RF_HAT
                g_cfg.rfhat_slot = (uint8_t)((g_cfg.rfhat_slot + 1) % RFHAT_COUNT);
                scales_cfg_save(&g_cfg);
                scales_ui_toast(scales_rfhat_name(g_cfg.rfhat_slot), 1100);
#else
                s_scr = SCR_SYSTEM;
#endif
            }
            return;
        }

        /* --- INDIVIDUAL TOOL SCREENS --- */
        if (s_scr == SCR_MAAT_RADAR) {
            if (ev->x >= 150 && ev->y >= 165) s_scr = SCR_MAAT_SPEC;
            else s_popup = POPUP_HELP;
            return;
        }
        if (s_scr == SCR_MAAT_SPEC) {
            if (ev->y > 120) {
                rf_scales_csi_toggle();
                scales_ui_toast("CSI TOMB TOGGLED", 1000);
            } else {
                s_scr = SCR_MAAT_RADAR;
            }
            return;
        }
        if (s_scr == SCR_FREQ_SCALES) {
            if (ev->x >= 228 && ev->y >= 160) {
                freq_tag_trackid();
                static freq_state_t fq_tmp; freq_engine_get_state(&fq_tmp);
                sd_store_log_trackid(&fq_tmp);
                scales_ui_toast("TRACKID TAGGED!", 1000);
            } else if (ev->x < 134) {
                freq_step_key(1);
                scales_ui_toast("KEY STEPPED", 650);
            } else {
                freq_tap_tempo();
                scales_ui_toast("TAP TEMPO", 550);
            }
            return;
        }
        if (s_scr == SCR_FREQ_TRACKID) {
            if (ev->x < 186 && ev->y >= 168) {
                freq_tag_trackid();
                static freq_state_t fq_tmp; freq_engine_get_state(&fq_tmp);
                sd_store_log_trackid(&fq_tmp);
                scales_ui_toast("TRACKID TAGGED!", 1000);
            } else if (ev->x >= 190 && ev->y >= 142 && ev->y < 172) {
                bool next_ap = !g_cfg.ap_enabled;
                rf_scales_set_ap(next_ap);
                scales_ui_toast(next_ap ? "WEB AP: OBSIDIA" : "SENTINEL+MESH", 1200);
            } else if (ev->x >= 190 && ev->y >= 172) {
                s_popup = POPUP_HELP;
            }
            return;
        }
        if (s_scr == SCR_DUAT_LAB) {
            if (ev->x >= 160 && ev->y >= 124) {
#if BOARD_HAS_RF_HAT
                g_cfg.rfhat_slot = (uint8_t)((g_cfg.rfhat_slot + 1) % RFHAT_COUNT);
                scales_cfg_save(&g_cfg);
                scales_ui_toast(scales_rfhat_name(g_cfg.rfhat_slot), 1100);
#else
                s_popup = POPUP_CONFIRM_LAB;
#endif
            }
            return;
        }
        if (s_scr == SCR_SYSTEM) {
            if (ev->y >= 134) {
                int idx = (ev->x - 8) / 77;
                if (idx == 0) {
                    bool next_ap = !g_cfg.ap_enabled;
                    rf_scales_set_ap(next_ap);
                    scales_ui_toast(next_ap ? "WEB AP: OBSIDIA" : "SENTINEL+MESH", 1200);
                } else if (idx == 1) {
                    g_cfg.aura_mode = (uint8_t)((g_cfg.aura_mode + 1) % AURA_COUNT);
                    scales_cfg_save(&g_cfg);
                    scales_ui_toast(scales_aura_name(g_cfg.aura_mode), 1000);
                } else if (idx == 2) {
                    rf_scales_cycle_sim();
                    scales_ui_toast("SIM CYCLED", 900);
                } else if (idx == 3) {
                    g_cfg.rotation_flip ^= 1;
                    gfx_apply_config();
                    scales_cfg_save(&g_cfg);
                    scales_ui_toast("FLIP 180", 900);
                }
            }
            return;
        }
#endif
    }

    /* Context-smart ACTION (Double-click on 1-button boards, BtnA on StickS3, Down on T-Deck) */
    if (ev->type == IN_ACTION) {
        switch (s_scr) {
            case SCR_HOME:
                if (s_imu.active) {
                    enter_pillar_by_zone(s_imu.zone);
                } else {
                    g_cfg.rotation_flip ^= 1;
                    gfx_apply_config();
                    scales_cfg_save(&g_cfg);
                    scales_ui_toast("FLIP 180", 900);
                }
                break;
            case SCR_MAAT_RADAR:
                g_cfg.aura_mode = (uint8_t)((g_cfg.aura_mode + 1) % AURA_COUNT);
                scales_cfg_save(&g_cfg);
                scales_ui_toast(scales_aura_name(g_cfg.aura_mode), 1100);
                break;
            case SCR_MAAT_SPEC:
                rf_scales_csi_toggle();
                scales_ui_toast("CSI TOMB GUARD", 1100);
                break;
            case SCR_FREQ_SCALES:
                freq_tag_trackid();
                { static freq_state_t fq_tmp; freq_engine_get_state(&fq_tmp); sd_store_log_trackid(&fq_tmp); }
                scales_ui_toast("TRACKID TAGGED!", 1100);
                break;
            case SCR_DUAT_LAB:
                rf_scales_toggle_beacon_lab();
                scales_ui_toast("BEACON LAB TOGGLE", 1100);
                break;
            case SCR_SYSTEM:
                rf_scales_cycle_sim();
                scales_ui_toast("SIM CYCLED", 1000);
                break;
            default:
                s_popup = POPUP_HELP;
                break;
        }
    }
}
