#include "led_aura.h"
#include "boards/board_hal.h"
#include "scales_cfg.h"

#include <math.h>
#include "driver/gpio.h"
#include "esp_rom_sys.h"

#if BOARD_LED_TYPE == LED_RGB_GPIO
#include "driver/ledc.h"
#elif BOARD_LED_TYPE == LED_WS2812
#include "driver/rmt_tx.h"
static rmt_channel_handle_t s_rmt = NULL;
static rmt_encoder_handle_t s_enc = NULL;
#endif

#if BOARD_LED_TYPE == LED_APA102
static void apa_byte(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        gpio_set_level(PIN_LED_DI, (b >> i) & 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_LED_CI, 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_LED_CI, 0);
    }
}
#endif

esp_err_t led_aura_init(void)
{
#if BOARD_LED_TYPE == LED_APA102
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_LED_CI) | (1ULL << PIN_LED_DI),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io);
    gpio_set_level(PIN_LED_CI, 0);
    gpio_set_level(PIN_LED_DI, 0);
    led_aura_set(0, 0, 0);
#elif BOARD_LED_TYPE == LED_RGB_GPIO
    ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_8_BIT,
        .timer_num = LEDC_TIMER_1, .freq_hz = 4000, .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&t);
    int pins[3] = { PIN_LED_R, PIN_LED_G, PIN_LED_B };
    ledc_channel_t chs[3] = { LEDC_CHANNEL_1, LEDC_CHANNEL_2, LEDC_CHANNEL_3 };
    for (int i = 0; i < 3; i++) {
        ledc_channel_config_t c = {
            .gpio_num = pins[i], .speed_mode = LEDC_LOW_SPEED_MODE,
            .channel = chs[i], .timer_sel = LEDC_TIMER_1,
            .duty = LED_RGB_ACTIVE_LOW ? 255 : 0,
        };
        ledc_channel_config(&c);
    }
#elif BOARD_LED_TYPE == LED_WS2812
    rmt_tx_channel_config_t tx = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = PIN_LED_WS2812,
        .mem_block_symbols = 64,
        .resolution_hz = 10000000,
        .trans_queue_depth = 2,
    };
    if (rmt_new_tx_channel(&tx, &s_rmt) == ESP_OK) {
        rmt_bytes_encoder_config_t ec = {
            .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },
            .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },
            .flags.msb_first = 1,
        };
        if (rmt_new_bytes_encoder(&ec, &s_enc) == ESP_OK) {
            rmt_enable(s_rmt);
        }
    }
#endif
    return ESP_OK;
}

void led_aura_set(uint8_t r, uint8_t g, uint8_t b)
{
#if BOARD_LED_TYPE == LED_APA102
    for (int i = 0; i < 4; i++) apa_byte(0x00);
    apa_byte(0xE0 | 14);
    apa_byte(b); apa_byte(g); apa_byte(r);
    for (int i = 0; i < 4; i++) apa_byte(0xFF);
#elif BOARD_LED_TYPE == LED_RGB_GPIO
    uint8_t vals[3] = { r, g, b };
    ledc_channel_t chs[3] = { LEDC_CHANNEL_1, LEDC_CHANNEL_2, LEDC_CHANNEL_3 };
    for (int i = 0; i < 3; i++) {
        uint32_t d = LED_RGB_ACTIVE_LOW ? (255U - vals[i]) : vals[i];
        ledc_set_duty(LEDC_LOW_SPEED_MODE, chs[i], d);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, chs[i]);
    }
#elif BOARD_LED_TYPE == LED_WS2812
    if (s_rmt && s_enc) {
        uint8_t grb[3] = { (uint8_t)(g >> 2), (uint8_t)(r >> 2), (uint8_t)(b >> 2) };
        rmt_transmit_config_t tc = { .loop_count = 0 };
        rmt_transmit(s_rmt, s_enc, grb, sizeof(grb), &tc);
    }
#else
    (void)r; (void)g; (void)b;
#endif
}

void led_aura_tick(uint32_t now_ms, uint8_t pillar, uint8_t threat,
                   uint8_t beat_energy, bool beat_pulse, bool drop_now)
{
    if (g_cfg.aura_mode == AURA_STEALTH) {
        led_aura_set(0, 0, 0);
        return;
    }
    float t = (float)now_ms * 0.001f;
    float br = 0.5f + 0.5f * sinf(t * 2.4f);

    if (g_cfg.aura_mode == AURA_CRIMSON_BREATH) {
        led_aura_set((uint8_t)(40 + 210 * br), 0, (uint8_t)(12 * br));
        return;
    }
    if (g_cfg.aura_mode == AURA_MAAT_GOLD) {
        led_aura_set((uint8_t)(60 + 185 * br), (uint8_t)(35 + 130 * br), 10);
        return;
    }
    if (g_cfg.aura_mode == AURA_BEAT_STROBE || pillar == 2 /* FREQ */) {
        if (drop_now) {
            bool fl = ((now_ms / 75) & 1) == 0;
            led_aura_set(fl ? 255 : 120, fl ? 210 : 0, fl ? 255 : 220);
        } else if (beat_pulse) {
            led_aura_set(255, 45, 95);
        } else {
            float e = 0.25f + 0.75f * ((float)beat_energy / 100.0f);
            led_aura_set((uint8_t)(180 * e), (uint8_t)(30 * e), (uint8_t)(220 * e));
        }
        return;
    }

    /* Adaptive Pillar Aura */
    if (threat >= 65) {
        bool fl = ((now_ms / 110) & 1) == 0;
        led_aura_set(fl ? 255 : 35, 0, fl ? 20 : 0);
    } else if (pillar == 1 /* MAAT Blue */) {
        led_aura_set((uint8_t)(15 * br), (uint8_t)(140 + 100 * br), (uint8_t)(180 + 75 * br));
    } else if (pillar == 3 /* DUAT Red */) {
        led_aura_set((uint8_t)(120 + 135 * br), (uint8_t)(15 * br), (uint8_t)(25 * br));
    } else {
        /* Home Scales: Gold-Crimson breathing */
        led_aura_set((uint8_t)(90 + 150 * br), (uint8_t)(30 + 60 * br), (uint8_t)(12 * br));
    }
}
