#pragma once
/*
 * OBSIDIA — Standalone DJ & Studio Audio DSP Engine (Zero Beat Commander)
 * Live 16kHz Mic BPM, Tap-Tempo, CDJ Pitch % Calculator, 24-Key Camelot Wheel,
 * 6 Musical Scales + Glowing Piano Mask, 12-Band Soundcheck RTA (Low/Mid/High),
 * Booth SPL dB + Peak Hold, and 4-Second PSRAM PCM Ring Buffer for TrackID Clips.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define FREQ_EQ_BINS      12
#define TRACKID_LOG_MAX   12

typedef enum {
    PHRASE_IDLE = 0,
    PHRASE_INTRO,
    PHRASE_GROOVE,
    PHRASE_BUILD,
    PHRASE_DROP,
    PHRASE_BREAK,
} freq_phrase_t;

typedef enum {
    FREQ_SRC_TAP = 0,     /* Manual tap-tempo & interactive Camelot/Scales */
    FREQ_SRC_MIC,         /* Live onboard I2S Mic DSP (T-Deck / StickS3) */
    FREQ_SRC_WEB_MIC,     /* Streamed from browser Web Audio API */
} freq_source_t;

typedef enum {
    SCALE_NATURAL_MINOR = 0,
    SCALE_MAJOR,
    SCALE_HARMONIC_MINOR,
    SCALE_DORIAN,
    SCALE_PHRYGIAN,
    SCALE_PENTATONIC,
    SCALE_MODE_COUNT
} freq_scale_mode_t;

typedef struct {
    uint32_t ts_sec;
    uint16_t bpm_x10;
    uint8_t  camelot_idx;
    uint8_t  energy;
    uint8_t  phrase;
    char     label[28];   /* Track title or saved clip name */
} trackid_tag_t;

typedef struct {
    freq_source_t     source;
    bool              mic_active;
    bool              mesh_tx_active; /* legacy compat (always false) */
    bool              mesh_rx_locked; /* legacy compat (always false) */
    uint32_t          mesh_rx_pkts;   /* legacy compat (always 0) */

    uint16_t          bpm_x10;
    uint16_t          target_bpm_x10; /* CDJ Pitch calculator target BPM */
    int16_t           pitch_pct_x100; /* e.g. +325 = +3.25% pitch shift */
    uint8_t           beat_phase;     /* 0..255 */
    bool              beat_hit;
    bool              drop_now;
    uint8_t           energy;         /* 0..100 */
    uint8_t           spl;            /* 0..100 normalized */
    uint8_t           spl_db;         /* ~52..112 dB estimated room SPL */
    uint8_t           peak_db;        /* slow-decay peak dB hold */
    uint8_t           low_pct;        /* 0..100 Soundcheck Low band */
    uint8_t           mid_pct;        /* 0..100 Soundcheck Mid band */
    uint8_t           high_pct;       /* 0..100 Soundcheck High band */
    freq_phrase_t     phrase;

    uint8_t           camelot_idx;    /* 0..23 */
    uint8_t           key_conf;       /* 0..100 */
    freq_scale_mode_t scale_mode;     /* 0..5 producer scale selector */
    uint16_t          scale_mask;     /* 12-bit C..B glowing piano note mask */
    uint8_t           chroma[12];     /* 0..100 live 12-semitone energy */
    uint8_t           eq[FREQ_EQ_BINS];

    char              last_id_status[40];
    uint8_t           tag_count;
    trackid_tag_t     tags[TRACKID_LOG_MAX];
} freq_state_t;

esp_err_t freq_engine_init(void);
void freq_engine_start_mesh(void); /* no-op stub (Beat Commander removed) */
void freq_engine_get_state(freq_state_t *out);

/* Interactive DJ & Producer Controls */
void freq_tap_tempo(void);
void freq_toggle_half_double(void);
void freq_step_target_bpm(int delta_bpm);
void freq_step_key(int delta);
void freq_set_camelot(uint8_t idx);
void freq_cycle_scale_mode(void);
void freq_tag_trackid(void);
void freq_set_last_id_status(const char *status, const char *tag_label);
size_t freq_copy_recent_pcm(int16_t *dst, size_t max_samples);
void freq_ingest_web_audio(uint16_t bpm_x10, uint8_t camelot_idx, uint8_t energy,
                           uint8_t spl, const uint8_t eq[FREQ_EQ_BINS]);

/* Camelot & Musical Scale Helpers */
const char *freq_camelot_code(uint8_t idx);    /* "1A".."12B" */
const char *freq_key_name(uint8_t idx);        /* "G#m", "Am", "C", ... */
uint8_t     freq_camelot_root(uint8_t idx);    /* 0=C .. 11=B */
uint8_t     freq_camelot_boost(uint8_t idx);   /* Energy Boost (+7 Camelot / +2 semitones) */
uint16_t    freq_scale_mask_for_key(uint8_t idx);
uint16_t    freq_scale_mask_for_mode(uint8_t root, freq_scale_mode_t mode);
const char *freq_scale_mode_name(freq_scale_mode_t mode);
void        freq_harmonic_neighbors(uint8_t idx, uint8_t *minus1, uint8_t *plus1, uint8_t *rel);
const char *freq_phrase_name(freq_phrase_t p);
const char *freq_source_name(freq_source_t s);
