#include "gfx_engine.h"
#include "nvs.h"
#include "obsidia_fonts.h"
#include "scales_cfg.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/task.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *TAG = "GFX";

/* Constant ~25 KB band height per layout tier (fits every ESP32/S3/C5 effortlessly!) */
#if BOARD_TIER == TIER_MICRO
  #define BAND_H 80   /* 160x80 = 1 band */
#elif BOARD_TIER == TIER_COMPACT
  #define BAND_H 45   /* 240x135 = 3 bands */
#else
  #define BAND_H 40   /* 320x240 = 6 bands */
#endif
#define NUM_BANDS ((SCREEN_H + BAND_H - 1) / BAND_H)

static spi_device_handle_t s_spi = NULL;
static SemaphoreHandle_t   s_spi_mtx = NULL;
static uint16_t           *s_band_fb = NULL;
static uint16_t           *s_dma_buf = NULL;
static int                 s_band_y0 = 0;
static int                 s_band_y1 = BAND_H;
/* Async pixel DMA: the band that was just flushed keeps streaming over SPI while the
 * next band is rendered into s_band_fb, roughly halving frame time on 320x240 decks. */
static spi_transaction_t   s_px_trans;
static bool                s_px_inflight = false;

/* Crisp 5x7 ASCII font (0x20..0x7E) */
static const uint8_t FONT5X7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},{0x00,0x1C,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1C,0x00},{0x14,0x08,0x3E,0x08,0x14},{0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00},{0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3E},
    {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},
    {0x40,0x40,0x40,0x40,0x40},{0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},
    {0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},{0x38,0x44,0x44,0x48,0x7F},
    {0x38,0x54,0x54,0x54,0x18},{0x08,0x7E,0x09,0x01,0x02},{0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78},{0x00,0x44,0x7D,0x40,0x00},{0x20,0x40,0x44,0x3D,0x00},
    {0x7F,0x10,0x28,0x44,0x00},{0x00,0x41,0x7F,0x40,0x00},{0x7C,0x04,0x18,0x04,0x78},
    {0x7C,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},{0x7C,0x14,0x14,0x14,0x08},
    {0x08,0x14,0x14,0x18,0x7C},{0x7C,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},
    {0x3C,0x40,0x30,0x40,0x3C},{0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},
    {0x44,0x64,0x54,0x4C,0x44},{0x00,0x08,0x36,0x41,0x00},{0x00,0x00,0x7F,0x00,0x00},
    {0x00,0x41,0x36,0x08,0x00},{0x10,0x08,0x08,0x10,0x08},
};

SemaphoreHandle_t gfx_spi_mutex(void) { return s_spi_mtx; }

static void lcd_cmd(uint8_t c)
{
    gpio_set_level(PIN_LCD_DC, 0);
    spi_transaction_t t = { .length = 8, .tx_buffer = &c };
    spi_device_polling_transmit(s_spi, &t);
}

static void lcd_data(const uint8_t *d, size_t n)
{
    if (!n) return;
    gpio_set_level(PIN_LCD_DC, 1);
    spi_transaction_t t = { .length = n * 8, .tx_buffer = d };
    spi_device_polling_transmit(s_spi, &t);
}

static void lcd_byte(uint8_t v) { lcd_data(&v, 1); }

void gfx_set_backlight(uint8_t percent)
{
    if (percent > 100) percent = 100;
    uint32_t duty = (percent * 255U) / 100U;
    if (LCD_BL_ACTIVE_LOW) duty = 255U - duty;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

/* Screen colour fix, kept in its own NVS key so the settings blob keeps its size:
 * bit0 swaps red/blue (MADCTL BGR), bit1 inverts colours. For panels that come in
 * more than one variant under the same board name (2.8" CYD). */
static uint8_t s_color_fix = 0;

static void color_fix_load(void)
{
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READONLY, &h) != ESP_OK) return;
    uint8_t v = 0;
    if (nvs_get_u8(h, "lcd_fix", &v) == ESP_OK) s_color_fix = v & 3;
    nvs_close(h);
}

uint8_t gfx_color_fix(void) { return s_color_fix; }

void gfx_cycle_color_fix(void)
{
    s_color_fix = (uint8_t)((s_color_fix + 1) & 3);
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "lcd_fix", s_color_fix);
        nvs_commit(h);
        nvs_close(h);
    }
    gfx_apply_config();
}

void gfx_apply_config(void)
{
    if (!s_spi) return;
    uint8_t mad = g_cfg.rotation_flip ? LCD_MADCTL_180 : LCD_MADCTL_0;
    if (s_color_fix & 1) mad ^= 0x08;
    bool inv = LCD_INVERT ^ ((s_color_fix >> 1) & 1);
    xSemaphoreTake(s_spi_mtx, portMAX_DELAY);
    lcd_cmd(0x36);
    lcd_byte(mad);
    lcd_cmd(inv ? 0x21 : 0x20);
    xSemaphoreGive(s_spi_mtx);
    gfx_set_backlight(g_cfg.brightness);
}

#if DISP_DRIVER == DISP_ILI9341
static bool s_panel_st7789 = false;
#endif
#if DISP_DRIVER == DISP_ILI9341 && PIN_LCD_MISO >= 0
/* The 2.8" CYD ships with either an ILI9341 or (two-USB "CYD2USB" boards) an ST7789
 * on the same pins. Read the panel ID (RDDID 0x04) at a slow clock to tell them apart:
 * an ST7789 answers 0x85 0x85 0x52, an ILI9341 answers zeros. The ILI9341 init would
 * otherwise write 0x23 to 0xC0, which on an ST7789 is LCMCTRL with XMV set: it cancels
 * the landscape MV bit and scrambles the picture. Returns true for an ST7789. */

static bool probe_st7789(void)
{
    spi_device_handle_t rd = NULL;
    spi_device_interface_config_t d = {
        .clock_speed_hz = 4 * 1000 * 1000, .mode = 0,
        .spics_io_num = PIN_LCD_CS, .queue_size = 1,
    };
    if (spi_bus_add_device(DISP_SPI_HOST, &d, &rd) != ESP_OK) return false;
    spi_device_acquire_bus(rd, portMAX_DELAY);
    uint8_t c = 0x04;
    gpio_set_level(PIN_LCD_DC, 0);
    spi_transaction_t t = { .length = 8, .tx_buffer = &c, .flags = SPI_TRANS_CS_KEEP_ACTIVE };
    spi_device_polling_transmit(rd, &t);
    gpio_set_level(PIN_LCD_DC, 1);
    spi_transaction_t r = { .length = 32, .rxlength = 32,
                            .flags = SPI_TRANS_USE_RXDATA | SPI_TRANS_USE_TXDATA };
    spi_device_polling_transmit(rd, &r);
    spi_device_release_bus(rd);
    spi_bus_remove_device(rd);

    uint32_t raw = ((uint32_t)r.rx_data[0] << 24) | ((uint32_t)r.rx_data[1] << 16) |
                   ((uint32_t)r.rx_data[2] << 8) | r.rx_data[3];
    uint32_t id1 = (raw >> 7) & 0xFFFFFF;   /* one dummy clock (datasheet) */
    uint32_t id0 = (raw >> 8) & 0xFFFFFF;   /* no dummy clock */
    bool st = ((id1 >> 16) == 0x85 && ((id1 >> 8) & 0xFF) == 0x85) ||
              ((id0 >> 16) == 0x85 && ((id0 >> 8) & 0xFF) == 0x85);
    ESP_LOGI(TAG, "panel RDDID raw %08lX -> %s", (unsigned long)raw, st ? "ST7789" : "ILI9341");
    return st;
}
#endif

static void park_pin_high(int pin)
{
    if (pin < 0) return;
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io);
    gpio_set_level(pin, 1);
}

esp_err_t gfx_init(void)
{
    s_spi_mtx = xSemaphoreCreateMutex();
    if (!s_spi_mtx) return ESP_ERR_NO_MEM;

#if BOARD_HAS_POWER_EN
    park_pin_high(PIN_POWER_EN);
    vTaskDelay(pdMS_TO_TICKS(50));
#endif
    /* Park shared SPI CS lines HIGH so SD / Touch / LoRa never collide during LCD init */
#if BOARD_HAS_SD && SD_SHARES_LCD_SPI
    park_pin_high(PIN_SD_CS);
#endif
#if BOARD_TOUCH_TYPE == TOUCH_XPT2046 && TOUCH_SHARES_LCD_SPI
    park_pin_high(PIN_TOUCH_CS);
#endif
#if BOARD_HAS_LORA
    park_pin_high(PIN_LORA_CS);
#endif

    size_t band_bytes = SCREEN_W * BAND_H * sizeof(uint16_t);
    s_band_fb = heap_caps_calloc(1, band_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    s_dma_buf = heap_caps_calloc(1, band_bytes, MALLOC_CAP_DMA);
    if (!s_band_fb || !s_dma_buf) {
        ESP_LOGE(TAG, "OOM allocating %uB band buffer", (unsigned)band_bytes);
        return ESP_ERR_NO_MEM;
    }

    park_pin_high(PIN_LCD_DC);
    if (PIN_LCD_RST >= 0) park_pin_high(PIN_LCD_RST);

    /* LEDC Backlight PWM */
    ledc_timer_config_t bt = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_8_BIT,
        .timer_num = LEDC_TIMER_0, .freq_hz = 5000, .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&bt);
    ledc_channel_config_t bc = {
        .gpio_num = PIN_LCD_BL, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0,
        .duty = LCD_BL_ACTIVE_LOW ? 255 : 0,
    };
    ledc_channel_config(&bc);

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = PIN_LCD_MISO,
        .sclk_io_num = PIN_LCD_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = (int)band_bytes + 64,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(DISP_SPI_HOST, &bus, SPI_DMA_CH_AUTO));
#if DISP_DRIVER == DISP_ILI9341 && PIN_LCD_MISO >= 0
    s_panel_st7789 = probe_st7789();
#endif

    spi_device_interface_config_t dev = {
        .clock_speed_hz = DISP_SPI_HZ,
        .mode = 0,
        .spics_io_num = PIN_LCD_CS,
        .queue_size = 2,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(DISP_SPI_HOST, &dev, &s_spi));

    if (PIN_LCD_RST >= 0) {
        gpio_set_level(PIN_LCD_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level(PIN_LCD_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(120));
    }

    xSemaphoreTake(s_spi_mtx, portMAX_DELAY);
    lcd_cmd(0x01); /* SWRESET */
    vTaskDelay(pdMS_TO_TICKS(120));
    lcd_cmd(0x11); /* SLPOUT */
    vTaskDelay(pdMS_TO_TICKS(120));

#if DISP_DRIVER == DISP_ST7735
    const uint8_t f1[] = {0x05, 0x3C, 0x3C};
    lcd_cmd(0xB1); lcd_data(f1, 3);
    lcd_cmd(0xB2); lcd_data(f1, 3);
    lcd_cmd(0xB4); lcd_byte(0x03);
    const uint8_t p1[] = {0xAB, 0x0B, 0x04};
    lcd_cmd(0xC0); lcd_data(p1, 3);
    lcd_cmd(0xC1); lcd_byte(0xC5);
    lcd_cmd(0xC5); lcd_byte(0x0F);
#elif DISP_DRIVER == DISP_ST7789 || DISP_DRIVER == DISP_ILI9341
#if DISP_DRIVER == DISP_ILI9341
    if (s_panel_st7789) {
#endif
    const uint8_t porch[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    lcd_cmd(0xB2); lcd_data(porch, 5);
    lcd_cmd(0xB7); lcd_byte(0x35);
    lcd_cmd(0xBB); lcd_byte(0x19);
    lcd_cmd(0xC0); lcd_byte(0x2C);
    lcd_cmd(0xC2); lcd_byte(0x01);
    lcd_cmd(0xC3); lcd_byte(0x12);
    lcd_cmd(0xC4); lcd_byte(0x20);
    lcd_cmd(0xC6); lcd_byte(0x0F);
    const uint8_t pw[] = {0xA4, 0xA1};
    lcd_cmd(0xD0); lcd_data(pw, 2);
#if DISP_DRIVER == DISP_ILI9341
    /* ST7789 on a CYD 2.8: clear LCMCTRL so MADCTL / inversion mean what the ILI9341
     * settings for this board say (MV|BGR landscape, no inversion) */
    lcd_cmd(0xC0); lcd_byte(0x00);
    } else {
    const uint8_t pwb[] = {0x00, 0xC1, 0x30};
    lcd_cmd(0xCF); lcd_data(pwb, 3);
    /* PWCTR1 VRH = 4.65 V. 0x24 rather than the usual 0x23 (4.60 V): if the panel is
     * really an ST7789 that the ID probe could not read, 0xC0 is LCMCTRL there, and
     * 0x24 sets only XBGR|XMH, where 0x23 sets XMV and XGS, which scramble the picture. */
    lcd_cmd(0xC0); lcd_byte(0x24);
    lcd_cmd(0xC1); lcd_byte(0x10);
    const uint8_t vcm[] = {0x3E, 0x28};
    lcd_cmd(0xC5); lcd_data(vcm, 2);
    lcd_cmd(0xC7); lcd_byte(0x86);
    const uint8_t frm[] = {0x00, 0x18};
    lcd_cmd(0xB1); lcd_data(frm, 2);
    }
#endif
#endif

    lcd_cmd(0x3A); lcd_byte(0x05); /* 16-bit RGB565 */
    lcd_cmd(0x13); /* NORON */
    vTaskDelay(pdMS_TO_TICKS(10));
    lcd_cmd(0x29); /* DISPON */
    vTaskDelay(pdMS_TO_TICKS(20));
    xSemaphoreGive(s_spi_mtx);

    color_fix_load();
    gfx_apply_config();
    ESP_LOGI(TAG, "%s display %dx%d ready (%d bands x %dpx, %uB RAM)",
             BOARD_NAME, SCREEN_W, SCREEN_H, NUM_BANDS, BAND_H, (unsigned)band_bytes);
    return ESP_OK;
}

static void flush_current_band(void)
{
    int bh = s_band_y1 - s_band_y0;
    if (bh <= 0) return;

    if (g_cfg.scanlines) {
        for (int ly = 0; ly < bh; ly++) {
            if (((s_band_y0 + ly) & 1) == 0) continue;
            uint16_t *row = &s_band_fb[ly * SCREEN_W];
            for (int x = 0; x < SCREEN_W; x++) {
                uint16_t c = row[x];
                uint16_t r = ((c >> 11) & 0x1F) * 13 >> 4;
                uint16_t g = ((c >> 5)  & 0x3F) * 13 >> 4;
                uint16_t b = (c & 0x1F) * 13 >> 4;
                row[x] = (uint16_t)((r << 11) | (g << 5) | b);
            }
        }
    }

    /* Wait for the previous band's DMA before reusing s_dma_buf (mutex still held) */
    if (s_px_inflight) {
        spi_transaction_t *done = NULL;
        spi_device_get_trans_result(s_spi, &done, portMAX_DELAY);
        s_px_inflight = false;
        xSemaphoreGive(s_spi_mtx);
    }

    /* RGB565 -> big-endian, two pixels per 32-bit word */
    int px_cnt = SCREEN_W * bh;
    const uint32_t *src32 = (const uint32_t *)s_band_fb;
    uint32_t *dst32 = (uint32_t *)s_dma_buf;
    int words = px_cnt >> 1;
    for (int i = 0; i < words; i++) {
        uint32_t v = src32[i];
        dst32[i] = ((v & 0x00FF00FFU) << 8) | ((v >> 8) & 0x00FF00FFU);
    }
    if (px_cnt & 1) {
        uint16_t c = s_band_fb[px_cnt - 1];
        s_dma_buf[px_cnt - 1] = (uint16_t)((c << 8) | (c >> 8));
    }

    uint16_t x0 = LCD_COL_OFF;
    uint16_t x1 = x0 + SCREEN_W - 1;
    uint16_t y0 = LCD_ROW_OFF + s_band_y0;
    uint16_t y1 = LCD_ROW_OFF + s_band_y1 - 1;
    uint8_t ca[4] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
    uint8_t ra[4] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};

    xSemaphoreTake(s_spi_mtx, portMAX_DELAY);
    lcd_cmd(0x2A); lcd_data(ca, 4);
    lcd_cmd(0x2B); lcd_data(ra, 4);
    lcd_cmd(0x2C);
    gpio_set_level(PIN_LCD_DC, 1);
    memset(&s_px_trans, 0, sizeof(s_px_trans));
    s_px_trans.length = (size_t)px_cnt * 16;
    s_px_trans.tx_buffer = s_dma_buf;
    if (spi_device_queue_trans(s_spi, &s_px_trans, portMAX_DELAY) == ESP_OK) {
        s_px_inflight = true;           /* mutex released when this DMA completes */
    } else {
        xSemaphoreGive(s_spi_mtx);
    }
}

static void finish_frame_dma(void)
{
    if (!s_px_inflight) return;
    spi_transaction_t *done = NULL;
    spi_device_get_trans_result(s_spi, &done, portMAX_DELAY);
    s_px_inflight = false;
    xSemaphoreGive(s_spi_mtx);
}

bool gfx_band_visible(int y, int h)
{
    return (y + h > s_band_y0) && (y < s_band_y1);
}

void gfx_render_frame(gfx_draw_fn_t draw_cb, void *ctx)
{
    if (!draw_cb || !s_band_fb) return;
    for (int b = 0; b < NUM_BANDS; b++) {
        s_band_y0 = b * BAND_H;
        s_band_y1 = s_band_y0 + BAND_H;
        if (s_band_y1 > SCREEN_H) s_band_y1 = SCREEN_H;
        draw_cb(ctx);
        flush_current_band();
    }
    finish_frame_dma();
}

uint16_t gfx_blend(uint16_t dst, uint16_t src, uint8_t alpha)
{
    if (alpha == 0) return dst;
    if (alpha == 255) return src;
    uint32_t inv = 255 - alpha;
    uint32_t dr = (dst >> 11) & 0x1F, dg = (dst >> 5) & 0x3F, db = dst & 0x1F;
    uint32_t sr = (src >> 11) & 0x1F, sg = (src >> 5) & 0x3F, sb = src & 0x1F;
    return (uint16_t)((((sr * alpha + dr * inv) >> 8) << 11) |
                      (((sg * alpha + dg * inv) >> 8) << 5)  |
                      (((sb * alpha + db * inv) >> 8)));
}

uint16_t gfx_lerp_col(uint16_t a, uint16_t b, uint8_t t)
{
    return gfx_blend(a, b, t);
}

void gfx_clear(uint16_t col)
{
    int n = SCREEN_W * (s_band_y1 - s_band_y0);
    for (int i = 0; i < n; i++) s_band_fb[i] = col;
}

void gfx_px(int x, int y, uint16_t col)
{
    if ((unsigned)x >= SCREEN_W || y < s_band_y0 || y >= s_band_y1) return;
    s_band_fb[(y - s_band_y0) * SCREEN_W + x] = col;
}

void gfx_px_a(int x, int y, uint16_t col, uint8_t alpha)
{
    if ((unsigned)x >= SCREEN_W || y < s_band_y0 || y >= s_band_y1) return;
    int idx = (y - s_band_y0) * SCREEN_W + x;
    s_band_fb[idx] = gfx_blend(s_band_fb[idx], col, alpha);
}

void gfx_hline(int x, int y, int w, uint16_t col)
{
    if (y < s_band_y0 || y >= s_band_y1 || w <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (w <= 0) return;
    uint16_t *p = &s_band_fb[(y - s_band_y0) * SCREEN_W + x];
    for (int i = 0; i < w; i++) p[i] = col;
}

void gfx_vline(int x, int y, int h, uint16_t col)
{
    if ((unsigned)x >= SCREEN_W || h <= 0) return;
    int y0 = (y < s_band_y0) ? s_band_y0 : y;
    int y1 = (y + h > s_band_y1) ? s_band_y1 : (y + h);
    for (int yy = y0; yy < y1; yy++) {
        s_band_fb[(yy - s_band_y0) * SCREEN_W + x] = col;
    }
}

void gfx_rect(int x, int y, int w, int h, uint16_t col)
{
    if (w <= 0 || h <= 0) return;
    gfx_hline(x, y, w, col);
    gfx_hline(x, y + h - 1, w, col);
    gfx_vline(x, y, h, col);
    gfx_vline(x + w - 1, y, h, col);
}

void gfx_fill_rect(int x, int y, int w, int h, uint16_t col)
{
    if (w <= 0 || h <= 0) return;
    int y0 = (y < s_band_y0) ? s_band_y0 : y;
    int y1 = (y + h > s_band_y1) ? s_band_y1 : (y + h);
    for (int yy = y0; yy < y1; yy++) gfx_hline(x, yy, w, col);
}

void gfx_fill_rect_a(int x, int y, int w, int h, uint16_t col, uint8_t alpha)
{
    if (w <= 0 || h <= 0) return;
    int y0 = (y < s_band_y0) ? s_band_y0 : y;
    int y1 = (y + h > s_band_y1) ? s_band_y1 : (y + h);
    int x0 = (x < 0) ? 0 : x;
    int x1 = (x + w > SCREEN_W) ? SCREEN_W : (x + w);
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = &s_band_fb[(yy - s_band_y0) * SCREEN_W];
        for (int xx = x0; xx < x1; xx++) {
            row[xx] = gfx_blend(row[xx], col, alpha);
        }
    }
}

void gfx_grad_v(int x, int y, int w, int h, uint16_t top_col, uint16_t bot_col)
{
    if (w <= 0 || h <= 0) return;
    int y0 = (y < s_band_y0) ? s_band_y0 : y;
    int y1 = (y + h > s_band_y1) ? s_band_y1 : (y + h);
    for (int yy = y0; yy < y1; yy++) {
        uint8_t t = (h > 1) ? (uint8_t)(((yy - y) * 255) / (h - 1)) : 0;
        gfx_hline(x, yy, w, gfx_lerp_col(top_col, bot_col, t));
    }
}

void gfx_grad_h(int x, int y, int w, int h, uint16_t left_col, uint16_t right_col)
{
    if (w <= 0 || h <= 0) return;
    int y0 = (y < s_band_y0) ? s_band_y0 : y;
    int y1 = (y + h > s_band_y1) ? s_band_y1 : (y + h);
    if (y0 >= y1) return;
    for (int i = 0; i < w; i++) {
        uint8_t t = (w > 1) ? (uint8_t)((i * 255) / (w - 1)) : 0;
        gfx_vline(x + i, y0, y1 - y0, gfx_lerp_col(left_col, right_col, t));
    }
}

void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint16_t col)
{
    if (r <= 1) { gfx_fill_rect(x, y, w, h, col); return; }
    if (y + h <= s_band_y0 || y >= s_band_y1) return;
    gfx_fill_rect(x + r, y, w - 2 * r, h, col);
    gfx_fill_rect(x, y + r, r, h - 2 * r, col);
    gfx_fill_rect(x + w - r, y + r, r, h - 2 * r, col);
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int)sqrtf((float)(r * r - dy * dy));
        if (dy < 0) {
            gfx_hline(x + r - dx, y + r + dy, dx, col);
            gfx_hline(x + w - r,  y + r + dy, dx, col);
        } else {
            gfx_hline(x + r - dx, y + h - r - 1 + dy, dx, col);
            gfx_hline(x + w - r,  y + h - r - 1 + dy, dx, col);
        }
    }
}

void gfx_round_rect(int x, int y, int w, int h, int r, uint16_t col)
{
    if (r <= 1) { gfx_rect(x, y, w, h, col); return; }
    if (y + h <= s_band_y0 || y >= s_band_y1) return;
    gfx_hline(x + r, y, w - 2 * r, col);
    gfx_hline(x + r, y + h - 1, w - 2 * r, col);
    gfx_vline(x, y + r, h - 2 * r, col);
    gfx_vline(x + w - 1, y + r, h - 2 * r, col);
    for (int dy = 0; dy <= r; dy++) {
        int dx = (int)sqrtf((float)(r * r - dy * dy));
        gfx_px(x + r - dx, y + r - dy, col);
        gfx_px(x + w - r - 1 + dx, y + r - dy, col);
        gfx_px(x + r - dx, y + h - r - 1 + dy, col);
        gfx_px(x + w - r - 1 + dx, y + h - r - 1 + dy, col);
    }
}

/* ---- anti-aliased rounded shapes -------------------------------------------
 * Corner pixels get partial coverage, so cards, pills and buttons have smooth
 * curves on the 565 panel instead of stair-stepped corners. */
static inline int aa_cov(float d, float r)
{
    float c = r - d + 0.5f;
    if (c <= 0.0f) return 0;
    if (c >= 1.0f) return 256;
    return (int)(c * 256.0f);
}

static int clamp_radius(int w, int h, int r)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    return r < 0 ? 0 : r;
}

static void span_a(int x, int y, int w, uint16_t col, uint8_t alpha)
{
    if (w <= 0 || y < s_band_y0 || y >= s_band_y1) return;
    if (alpha == 255) gfx_hline(x, y, w, col);
    else gfx_fill_rect_a(x, y, w, 1, col, alpha);
}

void gfx_fill_round_rect_aa(int x, int y, int w, int h, int r, uint16_t col, uint8_t alpha)
{
    if (w <= 0 || h <= 0 || y + h <= s_band_y0 || y >= s_band_y1) return;
    r = clamp_radius(w, h, r);
    if (r < 1) {
        if (alpha == 255) gfx_fill_rect(x, y, w, h, col); else gfx_fill_rect_a(x, y, w, h, col, alpha);
        return;
    }
    if (alpha == 255) gfx_fill_rect(x, y + r, w, h - 2 * r, col);
    else gfx_fill_rect_a(x, y + r, w, h - 2 * r, col, alpha);
    for (int i = 0; i < r; i++) {
        int yt = y + i, yb = y + h - 1 - i;
        bool vt = yt >= s_band_y0 && yt < s_band_y1, vb = yb >= s_band_y0 && yb < s_band_y1;
        if (!vt && !vb) continue;
        float dy = (float)r - ((float)i + 0.5f);
        int solid = r;                       /* first fully covered column */
        for (int j = 0; j < r; j++) {
            float dx = (float)r - ((float)j + 0.5f);
            int c = aa_cov(sqrtf(dx * dx + dy * dy), (float)r);
            if (c >= 256) { solid = j; break; }
            if (c <= 0) continue;
            uint8_t a = (uint8_t)((c * alpha) >> 8);
            if (vt) { gfx_px_a(x + j, yt, col, a); gfx_px_a(x + w - 1 - j, yt, col, a); }
            if (vb && yb != yt) { gfx_px_a(x + j, yb, col, a); gfx_px_a(x + w - 1 - j, yb, col, a); }
        }
        if (vt) span_a(x + solid, yt, w - 2 * solid, col, alpha);
        if (vb && yb != yt) span_a(x + solid, yb, w - 2 * solid, col, alpha);
    }
}

/* Corner arcs of thickness t; full = also the straight edges, else `len` px of
 * edge next to each arc (a rounded HUD bracket). */
static void round_frame(int x, int y, int w, int h, int r, int t, int len, bool full, uint16_t col)
{
    if (w <= 0 || h <= 0 || y + h <= s_band_y0 || y >= s_band_y1) return;
    r = clamp_radius(w, h, r);
    if (t < 1) t = 1;
    int ex = full ? w - 2 * r : len, ey = full ? h - 2 * r : len;
    if (ex > w - 2 * r) ex = w - 2 * r;
    if (ey > h - 2 * r) ey = h - 2 * r;
    for (int k = 0; k < t; k++) {
        if (full) {
            gfx_hline(x + r, y + k, ex, col);          gfx_hline(x + r, y + h - 1 - k, ex, col);
            gfx_vline(x + k, y + r, ey, col);          gfx_vline(x + w - 1 - k, y + r, ey, col);
        } else if (len > 0) {
            gfx_hline(x + r, y + k, ex, col);          gfx_hline(x + w - r - ex, y + k, ex, col);
            gfx_hline(x + r, y + h - 1 - k, ex, col);  gfx_hline(x + w - r - ex, y + h - 1 - k, ex, col);
            gfx_vline(x + k, y + r, ey, col);          gfx_vline(x + k, y + h - r - ey, ey, col);
            gfx_vline(x + w - 1 - k, y + r, ey, col);  gfx_vline(x + w - 1 - k, y + h - r - ey, ey, col);
        }
    }
    if (r < 1) return;
    for (int i = 0; i < r; i++) {
        int yt = y + i, yb = y + h - 1 - i;
        bool vt = yt >= s_band_y0 && yt < s_band_y1, vb = yb >= s_band_y0 && yb < s_band_y1;
        if (!vt && !vb) continue;
        float dy = (float)r - ((float)i + 0.5f);
        for (int j = 0; j < r; j++) {
            float dx = (float)r - ((float)j + 0.5f);
            float d = sqrtf(dx * dx + dy * dy);
            int c = aa_cov(d, (float)r) - aa_cov(d, (float)(r - t));
            if (c <= 0) continue;
            uint8_t a = (uint8_t)(c >= 256 ? 255 : c);
            if (vt) { gfx_px_a(x + j, yt, col, a); gfx_px_a(x + w - 1 - j, yt, col, a); }
            if (vb && yb != yt) { gfx_px_a(x + j, yb, col, a); gfx_px_a(x + w - 1 - j, yb, col, a); }
        }
    }
}

void gfx_round_rect_aa(int x, int y, int w, int h, int r, uint16_t col)
{
    round_frame(x, y, w, h, r, 1, 0, true, col);
}

void gfx_round_corners_aa(int x, int y, int w, int h, int r, int len, int t, uint16_t col)
{
    round_frame(x, y, w, h, r, t, len, false, col);
}

void gfx_glass_card(int x, int y, int w, int h, uint16_t accent_col, bool active)
{
    if (y + h <= s_band_y0 || y >= s_band_y1) return;
    uint16_t top = active ? gfx_blend(COL_CARD, accent_col, 44) : COL_CARD_HI;
    uint16_t bot = COL_BG;
    gfx_grad_v(x + 1, y + 1, w - 2, h - 2, top, bot);
    uint16_t bdr = active ? accent_col : gfx_blend(COL_BORDER, accent_col, 65);
    gfx_round_rect(x, y, w, h, 3, bdr);
    /* Top glowing accent bevel */
    gfx_hline(x + 4, y, w - 8, active ? COL_GOLD_BRIGHT : accent_col);
}

void gfx_line(int x0, int y0, int x1, int y1, uint16_t col)
{
    int miny = y0 < y1 ? y0 : y1;
    int maxy = y0 > y1 ? y0 : y1;
    if (maxy < s_band_y0 || miny >= s_band_y1) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (1) {
        gfx_px(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_thick_line(int x0, int y0, int x1, int y1, uint16_t col)
{
    gfx_line(x0, y0, x1, y1, col);
    gfx_line(x0, y0 + 1, x1, y1 + 1, col);
    gfx_line(x0 + 1, y0, x1 + 1, y1, col);
}

void gfx_circle(int cx, int cy, int r, uint16_t col)
{
    if (cy + r < s_band_y0 || cy - r >= s_band_y1) return;
    int x = r, y = 0, err = 1 - x;
    while (x >= y) {
        gfx_px(cx + x, cy + y, col); gfx_px(cx + y, cy + x, col);
        gfx_px(cx - y, cy + x, col); gfx_px(cx - x, cy + y, col);
        gfx_px(cx - x, cy - y, col); gfx_px(cx - y, cy - x, col);
        gfx_px(cx + y, cy - x, col); gfx_px(cx + x, cy - y, col);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x + 1); }
    }
}

void gfx_fill_circle(int cx, int cy, int r, uint16_t col)
{
    if (cy + r < s_band_y0 || cy - r >= s_band_y1) return;
    for (int dy = -r; dy <= r; dy++) {
        int yy = cy + dy;
        if (yy < s_band_y0 || yy >= s_band_y1) continue;
        int dx = (int)sqrtf((float)(r * r - dy * dy));
        gfx_hline(cx - dx, yy, 2 * dx + 1, col);
    }
}

void gfx_glow_dot(int cx, int cy, int r, uint16_t core_col, uint16_t halo_col)
{
    if (cy + r + 3 < s_band_y0 || cy - r - 3 >= s_band_y1) return;
    for (int dy = -(r + 3); dy <= r + 3; dy++) {
        int yy = cy + dy;
        if (yy < s_band_y0 || yy >= s_band_y1) continue;
        for (int dx = -(r + 3); dx <= r + 3; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= r * r) gfx_px(cx + dx, yy, core_col);
            else if (d2 <= (r + 2) * (r + 2)) gfx_px_a(cx + dx, yy, halo_col, 130);
            else if (d2 <= (r + 3) * (r + 3)) gfx_px_a(cx + dx, yy, halo_col, 55);
        }
    }
}

void gfx_ring_arc(int cx, int cy, int r_in, int r_out, float deg0, float deg1, uint16_t col)
{
    if (cy + r_out < s_band_y0 || cy - r_out >= s_band_y1) return;
    float step = 3.0f;
    for (float a = deg0; a <= deg1; a += step) {
        float rad = a * (float)(M_PI / 180.0);
        float ca = cosf(rad), sa = sinf(rad);
        for (int r = r_in; r <= r_out; r++) {
            gfx_px(cx + (int)(ca * r), cy + (int)(sa * r), col);
        }
    }
}

void gfx_blit(int x, int y, int w, int h, const uint16_t *src, bool key_black)
{
    if (!src || y + h <= s_band_y0 || y >= s_band_y1) return;
    int j0 = (y < s_band_y0) ? (s_band_y0 - y) : 0;
    int j1 = (y + h > s_band_y1) ? (s_band_y1 - y) : h;
    for (int j = j0; j < j1; j++) {
        const uint16_t *row = &src[j * w];
        uint16_t *dst = &s_band_fb[(y + j - s_band_y0) * SCREEN_W];
        for (int i = 0; i < w; i++) {
            int xx = x + i;
            if ((unsigned)xx >= SCREEN_W) continue;
            uint16_t c = row[i];
            if (key_black && c == 0x0000) continue;
            dst[xx] = c;
        }
    }
}

void gfx_blit_scan(int x, int y, int w, int h, const uint16_t *src, int reveal_rows, int glitch_px)
{
    if (!src) return;
    if (reveal_rows > h) reveal_rows = h;
    if (y + reveal_rows < s_band_y0 || y >= s_band_y1) return;
    int j0 = (y < s_band_y0) ? (s_band_y0 - y) : 0;
    int j1 = (y + reveal_rows > s_band_y1) ? (s_band_y1 - y) : reveal_rows;
    for (int j = j0; j < j1; j++) {
        int gx = (glitch_px && ((j & 3) == 0)) ? glitch_px : 0;
        const uint16_t *row = &src[j * w];
        uint16_t *dst = &s_band_fb[(y + j - s_band_y0) * SCREEN_W];
        for (int i = 0; i < w; i++) {
            int xx = x + i + gx;
            if ((unsigned)xx >= SCREEN_W) continue;
            uint16_t c = row[i];
            if (c != 0x0000) dst[xx] = c;
        }
    }
    if (reveal_rows > 0 && reveal_rows < h) {
        gfx_hline(x, y + reveal_rows, w, COL_CRIMSON_GLOW);
    }
}

void gfx_char(int x, int y, char c, uint16_t col, uint8_t scale)
{
    if (!scale) scale = 1;
    if (y + 7 * scale <= s_band_y0 || y >= s_band_y1) return;
    if (c < 0x20 || c > 0x7E) c = '?';
    const uint8_t *g = FONT5X7[c - 0x20];
    if (scale == 1) {
        for (int cx = 0; cx < 5; cx++) {
            uint8_t b = g[cx];
            for (int cy = 0; cy < 7; cy++) {
                if (b & (1 << cy)) gfx_px(x + cx, y + cy, col);
            }
        }
    } else {
        for (int cx = 0; cx < 5; cx++) {
            uint8_t b = g[cx];
            for (int cy = 0; cy < 7; cy++) {
                if (b & (1 << cy)) gfx_fill_rect(x + cx * scale, y + cy * scale, scale, scale, col);
            }
        }
    }
}

void gfx_text(int x, int y, const char *s, uint16_t col, uint8_t scale)
{
    if (!s) return;
    if (!scale) scale = 1;
    if (y + 7 * scale <= s_band_y0 || y >= s_band_y1) return;
    int step = 6 * scale;
    while (*s) {
        gfx_char(x, y, *s++, col, scale);
        x += step;
    }
}

void gfx_text_right(int rx, int y, const char *s, uint16_t col, uint8_t scale)
{
    if (!s) return;
    if (!scale) scale = 1;
    int w = (int)strlen(s) * 6 * scale - scale;
    gfx_text(rx - w, y, s, col, scale);
}

void gfx_text_center(int cx, int y, const char *s, uint16_t col, uint8_t scale)
{
    if (!s) return;
    if (!scale) scale = 1;
    int w = (int)strlen(s) * 6 * scale - scale;
    gfx_text(cx - w / 2, y, s, col, scale);
}

void gfx_printf(int x, int y, uint16_t col, uint8_t scale, const char *fmt, ...)
{
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    gfx_text(x, y, buf, col, scale);
}

void gfx_ticker(int x, int y, int w, const char *msg, int scroll_px, uint16_t col)
{
    if (!msg || !*msg || y + 7 <= s_band_y0 || y >= s_band_y1) return;
    int len = (int)strlen(msg);
    int total_w = len * 6;
    if (total_w <= w) { gfx_text(x, y, msg, col, 1); return; }
    int cycle = total_w + 28;
    int off = scroll_px % cycle;
    for (int copy = 0; copy < 2; copy++) {
        int bx = x - off + copy * cycle;
        for (int i = 0; i < len; i++) {
            int gx = bx + i * 6;
            if (gx + 5 < x || gx >= x + w) continue;
            char c = msg[i];
            if (c < 0x20 || c > 0x7E) c = ' ';
            const uint8_t *g = FONT5X7[c - 0x20];
            for (int cx = 0; cx < 5; cx++) {
                int px = gx + cx;
                if (px < x || px >= x + w) continue;
                uint8_t b = g[cx];
                for (int cy = 0; cy < 7; cy++) {
                    if (b & (1 << cy)) gfx_px(px, y + cy, col);
                }
            }
        }
    }
}

void gfx_blit_a4(int x, int y, int w, int h, const uint16_t *rgb, const uint8_t *alpha4)
{
    if (!rgb || !alpha4 || w <= 0 || h <= 0) return;
    int y0 = (y < s_band_y0) ? s_band_y0 : y;
    int y1 = (y + h > s_band_y1) ? s_band_y1 : (y + h);
    if (y0 >= y1) return;
    int row_bytes = (w + 1) >> 1;
    for (int sy = y0 - y; sy < y1 - y; sy++) {
        int dy = y + sy;
        uint16_t *dst_row = &s_band_fb[(dy - s_band_y0) * SCREEN_W];
        const uint16_t *src_row = &rgb[sy * w];
        const uint8_t  *a_row   = &alpha4[sy * row_bytes];
        for (int sx = 0; sx < w; sx++) {
            int dx = x + sx;
            if ((unsigned)dx >= SCREEN_W) continue;
            uint8_t byte = a_row[sx >> 1];
            uint8_t a4 = (sx & 1) ? (byte & 0x0F) : (byte >> 4);
            if (a4 == 0) continue;
            if (a4 == 15) {
                dst_row[dx] = src_row[sx];
            } else {
                dst_row[dx] = gfx_blend(dst_row[dx], src_row[sx], (uint8_t)(a4 * 17));
            }
        }
    }
}

static const obsidia_font_t *pick_rfont(gfx_rfont_t font)
{
    switch (font) {
    case RFONT_LG: return &font_round_lg;
    case RFONT_MD: return &font_round_md;
    default:       return &font_round_sm;
    }
}

int gfx_rtext_w(const char *s, gfx_rfont_t font)
{
    if (!s) return 0;
    const obsidia_font_t *f = pick_rfont(font);
    int w = 0;
    while (*s) {
        uint8_t c = (uint8_t)*s++;
        if (c < f->first_ch || c > f->last_ch) c = ' ';
        w += f->glyphs[c - f->first_ch].xadv;
    }
    return w;
}

void gfx_rtext(int x, int y, const char *s, uint16_t col, gfx_rfont_t font)
{
    if (!s || !*s) return;
    const obsidia_font_t *f = pick_rfont(font);
    if (y + f->line_h + 4 <= s_band_y0 || y - 2 >= s_band_y1) return;
    int cx = x;
    while (*s) {
        uint8_t c = (uint8_t)*s++;
        if (c < f->first_ch || c > f->last_ch) c = ' ';
        const obsidia_glyph_t *g = &f->glyphs[c - f->first_ch];
        if (g->w > 0 && g->h > 0) {
            int gx = cx + g->xoff;
            int gy = y + g->yoff;
            int y0 = (gy < s_band_y0) ? s_band_y0 : gy;
            int y1 = (gy + g->h > s_band_y1) ? s_band_y1 : (gy + g->h);
            int row_bytes = (g->w + 1) >> 1;
            const uint8_t *bm = &f->bitmap[g->offset];
            for (int dy = y0; dy < y1; dy++) {
                int sy = dy - gy;
                uint16_t *dst_row = &s_band_fb[(dy - s_band_y0) * SCREEN_W];
                const uint8_t *a_row = &bm[sy * row_bytes];
                for (int sx = 0; sx < g->w; sx++) {
                    int dx = gx + sx;
                    if ((unsigned)dx >= SCREEN_W) continue;
                    uint8_t byte = a_row[sx >> 1];
                    uint8_t a4 = (sx & 1) ? (byte & 0x0F) : (byte >> 4);
                    if (a4 == 0) continue;
                    if (a4 == 15) dst_row[dx] = col;
                    else dst_row[dx] = gfx_blend(dst_row[dx], col, (uint8_t)(a4 * 17));
                }
            }
        }
        cx += g->xadv;
    }
}

void gfx_rtext_center(int cx, int y, const char *s, uint16_t col, gfx_rfont_t font)
{
    if (!s) return;
    int w = gfx_rtext_w(s, font);
    gfx_rtext(cx - w / 2, y, s, col, font);
}

void gfx_rtext_right(int rx, int y, const char *s, uint16_t col, gfx_rfont_t font)
{
    if (!s) return;
    int w = gfx_rtext_w(s, font);
    gfx_rtext(rx - w, y, s, col, font);
}

void gfx_rprintf(int x, int y, uint16_t col, gfx_rfont_t font, const char *fmt, ...)
{
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    gfx_rtext(x, y, buf, col, font);
}
