#pragma once
/*
 * ANUBIS // SCALEWATCH — Adaptive 3-Tier Interactive Menu & Animated UI Engine
 * Renders seamlessly across Micro (160x80), Compact (240x135), and Touch Deck (320x240).
 */
#include <stdbool.h>
#include <stdint.h>
#include "freq_engine.h"
#include "imu_hal.h"
#include "input_hal.h"
#include "rf_scales.h"

typedef enum {
    SCR_HOME = 0,       /* Interactive Scales of Anubis 3-Pillar Launcher */
    SCR_MAAT_RADAR,     /* Blue Team: Anubis Eye BLE/Drone Radar + Threat Gauge */
    SCR_MAAT_SPEC,      /* Blue Team: Dual-Band 2.4G + 5G Darkwave Spectrum + CSI */
    SCR_FREQ_SCALES,    /* Music: Animated Camelot Wheel + Glowing Piano + BPM/Drop */
    SCR_DUAT_LAB,       /* Red Team: Target Posture, Probe OSINT, Beacon Lab & RF-HAT */
    SCR_SYSTEM,         /* System: Web Deck AP, LED Aura, Simulator, SD & Diagnostics */
    /* Pillar Sub-Menus & Dedicated Tools (Interactive Menu System) */
    SCR_MENU_MAAT,      /* MA'AT Blue Team 2x2 Menu */
    SCR_MENU_FREQ,      /* FREQ Musical Scales 2x2 Menu */
    SCR_MENU_DUAT,      /* DUAT Red Team 2x2 Menu */
    SCR_FREQ_TRACKID,   /* TrackID Setlist Log + Beat-Commander Mesh Hub */
    SCR_COUNT
} scales_screen_t;

void scales_ui_init(void);
void scales_ui_play_boot(void);
void scales_ui_handle_input(const input_event_t *ev);
void scales_ui_render(const rf_state_t *rf, const freq_state_t *fq, uint32_t now_ms);
void scales_ui_set_screen(scales_screen_t scr);
scales_screen_t scales_ui_get_screen(void);
uint8_t scales_ui_active_pillar(void); /* 0=Home, 1=MA'AT, 2=FREQ, 3=DUAT */
void scales_ui_toast(const char *msg, uint32_t dur_ms);
void scales_ui_open_help(void);
void scales_ui_update_imu(const imu_state_t *imu);
