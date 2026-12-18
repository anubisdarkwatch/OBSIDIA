#pragma once
/*
 * OBSIDIA — Soft-Rounded 2-Level Carousel OS for LilyGo T-Deck (320x240)
 * Uses anti-aliased Arial Rounded MT Bold + Calibri typography and
 * Nano Banana 4-bit alpha sculpted 3D obsidian-and-gold medallions.
 */
#include <stdint.h>
#include "freq_engine.h"
#include "input_hal.h"
#include "lora_mesh.h"
#include "rf_scales.h"

void obsidia_ui_init(void);
void obsidia_ui_play_boot(void);
uint8_t obsidia_ui_active_pillar(void);   /* LED aura: 0 home, 1 blue, 2 audio, 3 red */
void obsidia_ui_handle_input(const input_event_t *ev);
void obsidia_ui_render(const rf_state_t *rf, const freq_state_t *fq,
                       const lora_state_t *lr, uint32_t now_ms);
