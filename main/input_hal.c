#include "input_hal.h"
#include "nvs.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"
#include "imu_hal.h"
#include "scales_cfg.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if BOARD_TOUCH_TYPE == TOUCH_XPT2046 && TOUCH_SHARES_LCD_SPI
#include "driver/spi_master.h"
static spi_device_handle_t s_touch_spi = NULL;
#endif

#if BOARD_TOUCH_TYPE == TOUCH_GT911 || BOARD_HAS_KEYBOARD || BOARD_MIC_TYPE != MIC_NONE
#include "driver/i2c_master.h"
static i2c_master_bus_handle_t s_i2c_bus = NULL;
#if BOARD_TOUCH_TYPE == TOUCH_GT911
static i2c_master_dev_handle_t s_gt911_dev = NULL;
static uint16_t s_gt911_xmax = 320;
static uint16_t s_gt911_ymax = 240;
static bool     s_gt911_portrait = false;
#endif
#if BOARD_HAS_KEYBOARD
static i2c_master_dev_handle_t s_kb_dev = NULL;
#endif
#endif

static const char *TAG = "INPUT";

/* ---- touch calibration (resistive panels), saved in NVS key "tcal" ---- */
typedef struct { int16_t xa, xb, ya, yb; uint8_t swap, magic; } touch_cal_t;
#define TCAL_MAGIC 0xA7
static touch_cal_t s_tcal = { 0 };

static void tcal_load(void)
{
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READONLY, &h) != ESP_OK) return;
    touch_cal_t c;
    size_t len = sizeof(c);
    if (nvs_get_blob(h, "tcal", &c, &len) == ESP_OK && len == sizeof(c) && c.magic == TCAL_MAGIC &&
        c.xa != c.xb && c.ya != c.yb) {
        s_tcal = c;
    }
    nvs_close(h);
}

bool input_hal_touch_calibrated(void) { return s_tcal.magic == TCAL_MAGIC; }

void input_hal_touch_set_cal(int16_t xa, int16_t xb, int16_t ya, int16_t yb, bool swap)
{
    touch_cal_t c = { xa, xb, ya, yb, (uint8_t)(swap ? 1 : 0), TCAL_MAGIC };
    s_tcal = c;
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "tcal", &c, sizeof(c));
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGI(TAG, "touch cal saved: x %d..%d y %d..%d swap %d", xa, xb, ya, yb, (int)swap);
}

#if BOARD_TOUCH_TYPE == TOUCH_XPT2046 && !TOUCH_SHARES_LCD_SPI
/* Bit-banged XPT2046 for classic CYD (separate pins CLK=25, CS=33, MOSI=32, MISO=39) */
static uint16_t xpt_xfer(uint8_t cmd)
{
    uint16_t val = 0;
    gpio_set_level(PIN_TOUCH_CS, 0);
    for (int i = 7; i >= 0; i--) {
        gpio_set_level(PIN_TOUCH_MOSI, (cmd >> i) & 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_TOUCH_CLK, 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_TOUCH_CLK, 0);
    }
    /* 16 clocks: one busy (null) bit, 12 data bits MSB first, 3 trailing zeros.
     * Reading only 12 clocks here used to drop the LSB and halve every value. */
    for (int i = 15; i >= 0; i--) {
        gpio_set_level(PIN_TOUCH_CLK, 1);
        esp_rom_delay_us(1);
        if (gpio_get_level(PIN_TOUCH_MISO)) val |= (1U << i);
        gpio_set_level(PIN_TOUCH_CLK, 0);
        esp_rom_delay_us(1);
    }
    gpio_set_level(PIN_TOUCH_CS, 1);
    return (uint16_t)((val >> 3) & 0x0FFF);
}
#elif BOARD_TOUCH_TYPE == TOUCH_XPT2046 && TOUCH_SHARES_LCD_SPI
static uint16_t xpt_xfer(uint8_t cmd)
{
    if (!s_touch_spi) return 0;
    uint8_t tx[3] = { cmd, 0, 0 };
    uint8_t rx[3] = { 0, 0, 0 };
    spi_transaction_t t = { .length = 24, .tx_buffer = tx, .rx_buffer = rx };
    SemaphoreHandle_t mtx = gfx_spi_mutex();
    if (mtx && xSemaphoreTake(mtx, pdMS_TO_TICKS(10)) == pdTRUE) {
        spi_device_polling_transmit(s_touch_spi, &t);
        xSemaphoreGive(mtx);
    }
    return (uint16_t)(((rx[1] << 8) | rx[2]) >> 3) & 0x0FFF;
}
#endif

static void cfg_input_pin(int pin)
{
    if (pin < 0) return;
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&io);
}

bool input_hal_has_resistive_touch(void) { return BOARD_TOUCH_TYPE == TOUCH_XPT2046; }

static uint16_t s_last_z = 0;
uint16_t input_hal_touch_last_z(void) { return s_last_z; }

bool input_hal_touch_raw(uint16_t *rx, uint16_t *ry)
{
#if BOARD_TOUCH_TYPE == TOUCH_XPT2046
    bool irq = (PIN_TOUCH_IRQ < 0) || (gpio_get_level(PIN_TOUCH_IRQ) == 0);
    s_last_z = xpt_xfer(0xB0);                   /* Z1: rises with pressure */
    if (!irq && s_last_z < 300) return false;    /* IRQ low, or clear pressure, counts */
    if (s_last_z < 40) return false;
    uint32_t sx = 0, sy = 0;
    int n = 0;
    for (int i = 0; i < 6; i++) {
        uint16_t x = xpt_xfer(0xD0), y = xpt_xfer(0x90);
        if (i == 0) continue;                    /* first pair settles the ADC */
        if (x < 40 || x > 4060 || y < 40 || y > 4060) continue;
        sx += x; sy += y; n++;
    }
    if (n < 2) return false;
    *rx = (uint16_t)(sx / n);
    *ry = (uint16_t)(sy / n);
    return true;
#else
    (void)rx; (void)ry;
    return false;
#endif
}

esp_err_t input_hal_init(void)
{
    tcal_load();
    cfg_input_pin(PIN_BTN_A);
    cfg_input_pin(PIN_BTN_B);

#if BOARD_HAS_TRACKBALL
    cfg_input_pin(PIN_TB_UP);
    cfg_input_pin(PIN_TB_DOWN);
    cfg_input_pin(PIN_TB_LEFT);
    cfg_input_pin(PIN_TB_RIGHT);
#endif

#if BOARD_TOUCH_TYPE == TOUCH_XPT2046 && !TOUCH_SHARES_LCD_SPI
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_CLK) | (1ULL << PIN_TOUCH_CS) | (1ULL << PIN_TOUCH_MOSI),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&out);
    gpio_set_level(PIN_TOUCH_CS, 1);
    gpio_set_level(PIN_TOUCH_CLK, 0);
    gpio_config_t in = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_MISO) | (1ULL << PIN_TOUCH_IRQ),
        .mode = GPIO_MODE_INPUT,
    };
    gpio_config(&in);
    ESP_LOGI(TAG, "CYD XPT2046 Touch ready");
#elif BOARD_TOUCH_TYPE == TOUCH_XPT2046 && TOUCH_SHARES_LCD_SPI
    spi_device_interface_config_t td = {
        .clock_speed_hz = 2 * 1000 * 1000,
        .mode = 0,
        .spics_io_num = PIN_TOUCH_CS,
        .queue_size = 1,
    };
    if (spi_bus_add_device(DISP_SPI_HOST, &td, &s_touch_spi) == ESP_OK) {
        ESP_LOGI(TAG, "NM-CYD-C5 Shared-SPI XPT2046 Touch ready");
    }
#endif

#if (BOARD_TOUCH_TYPE == TOUCH_GT911 || BOARD_HAS_KEYBOARD || BOARD_MIC_TYPE != MIC_NONE) && defined(PIN_I2C_SDA)
#if BOARD_TOUCH_TYPE == TOUCH_GT911 && defined(PIN_TOUCH_RST) && defined(PIN_TOUCH_INT)
    /* Hardware reset GT911 into I2C address 0x5D (INT=LOW during RST pulse) */
    gpio_config_t tio = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_RST) | (1ULL << PIN_TOUCH_INT),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&tio);
    gpio_set_level(PIN_TOUCH_INT, 0);
    gpio_set_level(PIN_TOUCH_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(60));
    gpio_config_t tin = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_INT),
        .mode = GPIO_MODE_INPUT,
    };
    gpio_config(&tin);
#elif BOARD_TOUCH_TYPE == TOUCH_GT911 && defined(PIN_TOUCH_INT)
    /* T-Deck: release TOUCH_INT (GPIO 16) as floating input and wait for GT911 boot */
    gpio_config_t tin = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_INT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
    };
    gpio_config(&tin);
    vTaskDelay(pdMS_TO_TICKS(120));
#endif
    s_i2c_bus = (i2c_master_bus_handle_t)imu_hal_get_i2c_bus();
    if (!s_i2c_bus) {
        i2c_master_bus_config_t bc = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = PIN_I2C_SDA,
            .scl_io_num = PIN_I2C_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };
        i2c_new_master_bus(&bc, &s_i2c_bus);
    }
    if (s_i2c_bus) {
#if BOARD_HAS_KEYBOARD
        i2c_device_config_t kd = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = TDECK_KB_I2C_ADDR,
            .scl_speed_hz = 100000,
        };
        i2c_master_bus_add_device(s_i2c_bus, &kd, &s_kb_dev);
#endif
#if BOARD_TOUCH_TYPE == TOUCH_GT911
        uint8_t gt_addr = 0;
        for (int tries = 0; tries < 5 && gt_addr == 0; tries++) {
            if (i2c_master_probe(s_i2c_bus, 0x5D, 50) == ESP_OK)      gt_addr = 0x5D;
            else if (i2c_master_probe(s_i2c_bus, 0x14, 50) == ESP_OK) gt_addr = 0x14;
            else vTaskDelay(pdMS_TO_TICKS(50));
        }
        if (gt_addr != 0) {
            i2c_device_config_t gd = {
                .dev_addr_length = I2C_ADDR_BIT_LEN_7,
                .device_address = gt_addr,
                .scl_speed_hz = 100000, /* 100kHz: rock-solid on shared T-Deck & CYD I2C buses */
            };
            if (i2c_master_bus_add_device(s_i2c_bus, &gd, &s_gt911_dev) == ESP_OK) {
                /* Put GT911 into normal coordinate read mode (0x8040 = 0x00) */
                uint8_t cmd_norm[3] = { 0x80, 0x40, 0x00 };
                i2c_master_transmit(s_gt911_dev, cmd_norm, 3, 40);
                uint8_t clr[3] = { 0x81, 0x4E, 0x00 };
                i2c_master_transmit(s_gt911_dev, clr, 3, 40);

                /* Read Product ID (0x8140) and configured X_MAX/Y_MAX (0x8048) */
                uint8_t id_reg[2] = { 0x81, 0x40 };
                uint8_t id[5] = { 0 };
                i2c_master_transmit_receive(s_gt911_dev, id_reg, 2, id, 4, 40);

                uint8_t cfg_reg[2] = { 0x80, 0x48 };
                uint8_t cfg[4] = { 0 };
                if (i2c_master_transmit_receive(s_gt911_dev, cfg_reg, 2, cfg, 4, 40) == ESP_OK) {
                    uint16_t xm = (uint16_t)((cfg[1] << 8) | cfg[0]);
                    uint16_t ym = (uint16_t)((cfg[3] << 8) | cfg[2]);
                    if (xm >= 120 && xm <= 1024 && ym >= 120 && ym <= 1024) {
                        s_gt911_xmax = xm;
                        s_gt911_ymax = ym;
                        s_gt911_portrait = (ym > xm);
                    }
                }
#if defined(GT911_PORTRAIT_RAW) && GT911_PORTRAIT_RAW
                s_gt911_portrait = true;
#endif
                ESP_LOGI(TAG, "GT911 FOUND at 0x%02X PID='%c%c%c%c' max=(%u,%u) portrait=%d",
                         gt_addr,
                         (id[0] >= 32 && id[0] < 127) ? id[0] : '?',
                         (id[1] >= 32 && id[1] < 127) ? id[1] : '?',
                         (id[2] >= 32 && id[2] < 127) ? id[2] : '?',
                         (id[3] >= 32 && id[3] < 127) ? id[3] : '?',
                         s_gt911_xmax, s_gt911_ymax, (int)s_gt911_portrait);
            }
        } else {
            ESP_LOGW(TAG, "GT911 NOT FOUND on I2C0 (probed 0x5D & 0x14)");
        }
#endif
        ESP_LOGI(TAG, "Shared I2C0 bus ready (SDA=%d SCL=%d)", PIN_I2C_SDA, PIN_I2C_SCL);
    }
#endif
    return ESP_OK;
}

void *input_hal_get_i2c_bus(void)
{
#if (BOARD_TOUCH_TYPE == TOUCH_GT911 || BOARD_HAS_KEYBOARD || BOARD_MIC_TYPE != MIC_NONE) && defined(PIN_I2C_SDA)
    return (void *)s_i2c_bus;
#else
    return NULL;
#endif
}

#if BOARD_TOUCH_TYPE == TOUCH_GT911
/* Finger-up gesture: horizontal swipe = card left/right, vertical swipe = list scroll, else tap */
static input_event_t gt_classify(int16_t sx, int16_t sy, int16_t lx, int16_t ly)
{
    input_event_t ev = { .type = IN_NONE };
    int dx = lx - sx, dy = ly - sy;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (adx >= 38 && adx >= ady) {
        ev.type = (dx < 0) ? IN_SWIPE_LEFT : IN_SWIPE_RIGHT;
    } else if (ady >= 30) {
        ev.type = (dy < 0) ? IN_DOWN : IN_UP;   /* finger up = content scrolls down */
    } else {
        ev.type = IN_TAP;
        ev.x = lx; ev.y = ly;
    }
    return ev;
}
#endif

input_event_t input_hal_poll(uint32_t now_ms)
{
    input_event_t ev = { .type = IN_NONE };

    /* 1. Primary Button A (Single / Double / Long Press) */
    static bool     a_prev = false, a_long = false;
    static uint32_t a_down = 0, a_up = 0;
    static uint8_t  a_clicks = 0;
    bool a_now = (PIN_BTN_A >= 0) && (gpio_get_level(PIN_BTN_A) == 0);

    if (a_now && !a_prev) { a_down = now_ms; a_long = false; }
    else if (a_now && a_prev && !a_long && (now_ms - a_down) >= 900) {
        a_long = true; a_clicks = 0;
        ev.type = IN_HOLD;
    } else if (!a_now && a_prev && !a_long && (now_ms - a_down) >= 28) {
        a_clicks++; a_up = now_ms;
    }
#if BOARD_HAS_TRACKBALL
    /* T-Deck trackball click: act immediately (no double-click wait), hold = back */
    if (ev.type == IN_HOLD) ev.type = IN_HOME;
    if (!a_now && a_clicks > 0 && ev.type == IN_NONE) { a_clicks = 0; ev.type = IN_ACTION; }
#endif
    if (!a_now && a_clicks > 0 && ev.type == IN_NONE) {
        if (a_clicks >= 2) { a_clicks = 0; ev.type = IN_ACTION; }
        else if ((now_ms - a_up) >= 230) {
            a_clicks = 0;
            ev.type = (PIN_BTN_B >= 0) ? IN_ACTION : IN_NEXT;
        }
    }
    a_prev = a_now;
    if (ev.type != IN_NONE) return ev;

    /* 2. Secondary Button B (M5StickS3: Short=NEXT, Long=HOME) */
#if PIN_BTN_B >= 0
    static bool b_prev = false, b_long = false;
    static uint32_t b_down = 0;
    bool b_now = (gpio_get_level(PIN_BTN_B) == 0);
    if (b_now && !b_prev) { b_down = now_ms; b_long = false; }
    else if (b_now && b_prev && !b_long && (now_ms - b_down) >= 750) {
        b_long = true; ev.type = IN_HOME;
    } else if (!b_now && b_prev && !b_long && (now_ms - b_down) >= 28) {
        ev.type = IN_NEXT;
    }
    b_prev = b_now;
    if (ev.type != IN_NONE) return ev;
#endif

    /* 3. T-Deck 5-Way Trackball */
#if BOARD_HAS_TRACKBALL
    static uint32_t tb_cool = 0;
    static int tb_l_p = 1, tb_r_p = 1, tb_u_p = 1, tb_d_p = 1;
    int l = gpio_get_level(PIN_TB_LEFT), r = gpio_get_level(PIN_TB_RIGHT);
    int u = gpio_get_level(PIN_TB_UP),   d = gpio_get_level(PIN_TB_DOWN);
    if (now_ms > tb_cool) {
        if (r != tb_r_p) { tb_cool = now_ms + 160; ev.type = IN_NEXT; }
        else if (l != tb_l_p) { tb_cool = now_ms + 160; ev.type = IN_PREV; }
        else if (u != tb_u_p) { tb_cool = now_ms + 120; ev.type = IN_UP; }
        else if (d != tb_d_p) { tb_cool = now_ms + 120; ev.type = IN_DOWN; }
    }
    tb_l_p = l; tb_r_p = r; tb_u_p = u; tb_d_p = d;
    if (ev.type != IN_NONE) return ev;
#endif

    /* 4. T-Deck I2C QWERTY Keyboard */
#if BOARD_HAS_KEYBOARD
    static uint32_t kb_last = 0;
    if (s_kb_dev && (now_ms - kb_last) >= 60) {
        kb_last = now_ms;
        uint8_t ch = 0;
        if (i2c_master_receive(s_kb_dev, &ch, 1, 10) == ESP_OK && ch != 0) {
            ev.type = IN_KEY;
            ev.key = (char)ch;
            return ev;
        }
    }
#endif

    /* 5. Resistive XPT2046 Touch (CYD & NM-CYD-C5) */
#if BOARD_TOUCH_TYPE == TOUCH_XPT2046
    static uint32_t t_cool = 0;
    if (now_ms > t_cool) {
        bool irq = (PIN_TOUCH_IRQ < 0) || (gpio_get_level(PIN_TOUCH_IRQ) == 0);
        uint16_t rx, ry;
        if (irq && input_hal_touch_raw(&rx, &ry)) {
            {
                {
                    int16_t sx, sy;
                    if (s_tcal.magic == TCAL_MAGIC) {
                        int32_t ax = s_tcal.swap ? ry : rx, ay = s_tcal.swap ? rx : ry;
                        sx = (int16_t)(TOUCH_CAL_MARGIN + (ax - s_tcal.xa) * (SCREEN_W - 1 - 2 * TOUCH_CAL_MARGIN) / (s_tcal.xb - s_tcal.xa));
                        sy = (int16_t)(TOUCH_CAL_MARGIN + (ay - s_tcal.ya) * (SCREEN_H - 1 - 2 * TOUCH_CAL_MARGIN) / (s_tcal.yb - s_tcal.ya));
                    } else {
                        sx = (int16_t)(((int32_t)(rx - 220) * SCREEN_W) / 3600);
                        sy = (int16_t)(((int32_t)(ry - 240) * SCREEN_H) / 3550);
                    }
                    if (g_cfg.rotation_flip) {   /* keep touch aligned with FLIP 180 */
                        sx = (int16_t)(SCREEN_W - 1 - sx);
                        sy = (int16_t)(SCREEN_H - 1 - sy);
                    }
                    if (sx < 0) sx = 0;
                    if (sx >= SCREEN_W) sx = SCREEN_W - 1;
                    if (sy < 0) sy = 0;
                    if (sy >= SCREEN_H) sy = SCREEN_H - 1;
                    t_cool = now_ms + 240;
                    ev.type = IN_TAP;
                    ev.x = sx; ev.y = sy;
                    return ev;
                }
            }
        }
    }
#endif

    /* 6. Capacitive GT911 Touch (LilyGo T-Deck & CYD 3.2" Cap) with Swipe + Tap */
#if BOARD_TOUCH_TYPE == TOUCH_GT911
    static bool     gt_down = false;
    static int16_t  gt_sx = 0, gt_sy = 0, gt_lx = 0, gt_ly = 0;
    static uint32_t gt_last_touch_ms = 0;
    static uint32_t gt_cool = 0;
    if (s_gt911_dev && now_ms > gt_cool) {
        uint8_t reg[2] = { 0x81, 0x4E };
        uint8_t st = 0;
        if (i2c_master_transmit_receive(s_gt911_dev, reg, 2, &st, 1, 40) == ESP_OK && (st & 0x80)) {
            uint8_t npts = st & 0x0F;
            if (npts > 0) {
                uint8_t pt_reg[2] = { 0x81, 0x50 };
                uint8_t pt[4] = {0};
                if (i2c_master_transmit_receive(s_gt911_dev, pt_reg, 2, pt, 4, 40) == ESP_OK) {
                    int16_t rx = (int16_t)((pt[1] << 8) | pt[0]);
                    int16_t ry = (int16_t)((pt[3] << 8) | pt[2]);
                    int16_t tx = rx, ty = ry;
                    if (s_gt911_portrait) {
                        if (!g_cfg.rotation_flip) {
                            tx = ry;
                            ty = (int16_t)(SCREEN_H - 1 - rx);
                        } else {
                            tx = (int16_t)(SCREEN_W - 1 - ry);
                            ty = rx;
                        }
                    } else if (g_cfg.rotation_flip) {
                        tx = (int16_t)(SCREEN_W - 1 - rx);
                        ty = (int16_t)(SCREEN_H - 1 - ry);
                    }
                    if (tx < 0) tx = 0;
                    if (tx >= SCREEN_W) tx = SCREEN_W - 1;
                    if (ty < 0) ty = 0;
                    if (ty >= SCREEN_H) ty = SCREEN_H - 1;

                    if (!gt_down) {
                        gt_down = true;
                        gt_sx = tx; gt_sy = ty;
                        ESP_LOGI(TAG, "GT911 down raw=(%d,%d) -> (%d,%d)", rx, ry, tx, ty);
                    }
                    gt_lx = tx; gt_ly = ty;
                    gt_last_touch_ms = now_ms;
                }
            } else if (gt_down) {
                /* Finger lifted cleanly */
                gt_down = false;
                gt_cool = now_ms + 160;
                ev = gt_classify(gt_sx, gt_sy, gt_lx, gt_ly);
            }
            uint8_t clr[3] = { 0x81, 0x4E, 0x00 };
            i2c_master_transmit(s_gt911_dev, clr, 3, 40);
            if (ev.type != IN_NONE) return ev;
        } else if (gt_down && (now_ms - gt_last_touch_ms) > 140) {
            /* Release timeout fallback if controller stops sending 0-point frame */
            gt_down = false;
            gt_cool = now_ms + 160;
            ev = gt_classify(gt_sx, gt_sy, gt_lx, gt_ly);
            return ev;
        }
    }
#endif

    return ev;
}
