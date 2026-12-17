#pragma once
/*
 * ANUBIS // SCALES OS — Persistent NVS Configuration
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum {
    AURA_ADAPTIVE = 0,  /* Pillar-reactive (Ma'at Cyan / Freq Beat / Duat Crimson) */
    AURA_BEAT_STROBE,   /* Pure Beat-Commander DJ strobe */
    AURA_CRIMSON_BREATH,/* Anubis signature obsidian-crimson pulse */
    AURA_MAAT_GOLD,     /* Egyptian Gold glow */
    AURA_STEALTH,       /* LED off */
    AURA_COUNT
} aura_mode_t;

typedef enum {
    RFHAT_CC1101 = 0,   /* NM-RF-HAT DIP 1: Sub-GHz */
    RFHAT_NRF24,        /* NM-RF-HAT DIP 2: 2.4GHz nRF24 */
    RFHAT_PN532,        /* NM-RF-HAT DIP 3: 13.56MHz NFC */
    RFHAT_IR,           /* NM-RF-HAT DIP 4: IR TX/RX */
    RFHAT_OOK433,       /* NM-RF-HAT DIP 5: 433MHz OOK */
    RFHAT_COUNT
} rfhat_slot_t;

typedef struct {
    uint8_t rotation_flip;
    uint8_t brightness;      /* 15..100 */
    uint8_t scanlines;       /* 0/1 */
    uint8_t aura_mode;       /* aura_mode_t */
    uint8_t ap_enabled;      /* 0=Sentinel/Mesh, 1=Web Command Deck AP */
    uint8_t csi_sensitivity; /* 1..10 */
    uint8_t lab_audit_armed; /* 0/1: explicit opt-in for DUAT lab tools */
    uint8_t rfhat_slot;      /* rfhat_slot_t for NM-CYD-C5 */
    uint8_t beat_role;       /* 0=AUTO (Conductor if mic, Follower if no mic), 1=CONDUCTOR, 2=FOLLOWER */
} scales_os_cfg_t;

extern scales_os_cfg_t g_cfg;

void scales_cfg_defaults(scales_os_cfg_t *c);
esp_err_t scales_cfg_load(scales_os_cfg_t *c);
esp_err_t scales_cfg_save(const scales_os_cfg_t *c);
const char *scales_aura_name(uint8_t mode);
const char *scales_rfhat_name(uint8_t slot);
