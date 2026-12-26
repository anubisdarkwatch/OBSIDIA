#pragma once
/*
 * ANUBIS // SCALES OS — Universal Adaptive Band-Rendered DMA Graphics Engine
 * Supports ST7735S (160x80), ST7789 (240x135 / 320x240), and ILI9341 (320x240)
 * using only ~25 KB working RAM across EVERY board (including no-PSRAM ESP32 CYD!).
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "boards/board_hal.h"

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* Signature ANUBIS // SCALES OS Palette */
#define COL_VOID          0x0000  /* Deep obsidian */
#define COL_BG            0x0800  /* #080103 obsidian crimson tint */
#define COL_CARD          0x1021  /* #14050A obsidian glass card */
#define COL_CARD_HI       0x2042  /* #220810 lifted card */
#define COL_BORDER        0x4842  /* #4D0A14 subtle crimson rim */
#define COL_CRIMSON       0xF886  /* #FF1133 Duat Red Team primary */
#define COL_CRIMSON_GLOW  0xFA2C  /* #FF4564 hot neon crimson */
#define COL_CRIMSON_DIM   0x6043  /* #600818 dark crimson trace */
#define COL_CRIMSON_DEEP  0x3021  /* #30040A very dark crimson */
#define COL_GOLD          0xE544  /* #E2AA24 Egyptian Ma'at gold */
#define COL_GOLD_BRIGHT   0xFE8C  /* #FFD166 bright gold highlight */
#define COL_GOLD_DIM      0x6241  /* #644808 muted gold */
#define COL_CYAN          0x06BF  /* #00D4FF Ma'at Blue Team primary */
#define COL_CYAN_GLOW     0x677F  /* #66ECFF bright ice cyan */
#define COL_CYAN_DIM      0x02B0  /* #005480 dim cyan trace */
#define COL_CYAN_DEEP     0x0148  /* #002840 deep blue card */
#define COL_VIOLET        0xA19F  /* #A030FF Darkwave Frequencies accent */
#define COL_VIOLET_DIM    0x408C  /* #401060 dim violet */
#define COL_MAGENTA       0xF81A  /* #FF00D4 rave synthwave pop */
#define COL_GREEN         0x072E  /* #00E676 clean / locked / nominal */
#define COL_GREEN_DIM     0x0326  /* #006430 dim nominal */
#define COL_BONE          0xF73D  /* #F0E6E8 bone white text */
#define COL_ASH           0x8BAF  /* #8A747A muted ash label */
#define COL_WHITE         0xFFFF

typedef void (*gfx_draw_fn_t)(void *ctx);

SemaphoreHandle_t gfx_spi_mutex(void);
esp_err_t gfx_init(void);
void gfx_apply_config(void);
/* Screen colour fix (0 normal, 1 swap R/B, 2 invert, 3 both), saved in NVS */
uint8_t gfx_color_fix(void);
void gfx_cycle_color_fix(void);
void gfx_set_backlight(uint8_t percent);

/* Execute a full frame render across all DMA bands (zero flicker, constant ~25KB RAM!) */
void gfx_render_frame(gfx_draw_fn_t draw_cb, void *ctx);

/* True if any row of [y, y+h) lies in the band currently being rendered (cheap culling) */
bool gfx_band_visible(int y, int h);

/* Color math */
uint16_t gfx_blend(uint16_t dst, uint16_t src, uint8_t alpha);
uint16_t gfx_lerp_col(uint16_t a, uint16_t b, uint8_t t); /* t 0..255 */

/* Drawing primitives (band-clipped automatically) */
void gfx_clear(uint16_t col);
void gfx_px(int x, int y, uint16_t col);
void gfx_px_a(int x, int y, uint16_t col, uint8_t alpha);
void gfx_hline(int x, int y, int w, uint16_t col);
void gfx_vline(int x, int y, int h, uint16_t col);
void gfx_rect(int x, int y, int w, int h, uint16_t col);
void gfx_fill_rect(int x, int y, int w, int h, uint16_t col);
void gfx_fill_rect_a(int x, int y, int w, int h, uint16_t col, uint8_t alpha);
void gfx_grad_v(int x, int y, int w, int h, uint16_t top_col, uint16_t bot_col);
void gfx_grad_h(int x, int y, int w, int h, uint16_t left_col, uint16_t right_col);
void gfx_round_rect(int x, int y, int w, int h, int r, uint16_t col);
void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint16_t col);
/* Anti-aliased rounded shapes (smooth corners) */
void gfx_fill_round_rect_aa(int x, int y, int w, int h, int r, uint16_t col, uint8_t alpha);
void gfx_round_rect_aa(int x, int y, int w, int h, int r, uint16_t col);
/* Rounded HUD brackets: the four corner arcs plus `len` px of each edge, `t` px thick */
void gfx_round_corners_aa(int x, int y, int w, int h, int r, int len, int t, uint16_t col);
void gfx_glass_card(int x, int y, int w, int h, uint16_t accent_col, bool active);
void gfx_line(int x0, int y0, int x1, int y1, uint16_t col);
void gfx_thick_line(int x0, int y0, int x1, int y1, uint16_t col);
void gfx_circle(int cx, int cy, int r, uint16_t col);
void gfx_fill_circle(int cx, int cy, int r, uint16_t col);
void gfx_glow_dot(int cx, int cy, int r, uint16_t core_col, uint16_t halo_col);
void gfx_ring_arc(int cx, int cy, int r_in, int r_out, float deg0, float deg1, uint16_t col);

/* Sprites & Typography */
void gfx_blit(int x, int y, int w, int h, const uint16_t *src, bool key_black);
void gfx_blit_a4(int x, int y, int w, int h, const uint16_t *rgb, const uint8_t *alpha4);
void gfx_blit_scan(int x, int y, int w, int h, const uint16_t *src, int reveal_rows, int glitch_px);
void gfx_char(int x, int y, char c, uint16_t col, uint8_t scale);
void gfx_text(int x, int y, const char *s, uint16_t col, uint8_t scale);
void gfx_text_right(int rx, int y, const char *s, uint16_t col, uint8_t scale);
void gfx_text_center(int cx, int y, const char *s, uint16_t col, uint8_t scale);
void gfx_printf(int x, int y, uint16_t col, uint8_t scale, const char *fmt, ...);
void gfx_ticker(int x, int y, int w, const char *msg, int scroll_px, uint16_t col);

/* Anti-aliased 4-bit Rounded Typography (Arial Rounded MT Bold + Calibri) */
typedef enum {
    RFONT_SM = 0, /* Calibri 12px */
    RFONT_MD = 1, /* Arial Rounded MT Bold 13px */
    RFONT_LG = 2, /* Arial Rounded MT Bold 19px */
} gfx_rfont_t;

int  gfx_rtext_w(const char *s, gfx_rfont_t font);
void gfx_rtext(int x, int y, const char *s, uint16_t col, gfx_rfont_t font);
void gfx_rtext_center(int cx, int y, const char *s, uint16_t col, gfx_rfont_t font);
void gfx_rtext_right(int rx, int y, const char *s, uint16_t col, gfx_rfont_t font);
void gfx_rprintf(int x, int y, uint16_t col, gfx_rfont_t font, const char *fmt, ...);
