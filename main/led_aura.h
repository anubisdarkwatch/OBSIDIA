#pragma once
/*
 * ANUBIS // SCALES OS — Universal Board RGB Aura Driver
 * Supports APA102 (T-Dongle-C5), RGB GPIO (CYD), WS2812 RMT (NM-CYD-C5), and LED_NONE.
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t led_aura_init(void);
void led_aura_set(uint8_t r, uint8_t g, uint8_t b);
void led_aura_tick(uint32_t now_ms, uint8_t pillar, uint8_t threat,
                   uint8_t beat_energy, bool beat_pulse, bool drop_now);
